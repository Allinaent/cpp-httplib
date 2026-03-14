#include "../include/file_upload_server.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <filesystem>

namespace fs = std::filesystem;

UploadServer::UploadServer(const std::string& dir, size_t max_size)
    : upload_dir(dir), max_file_size(max_size) {
    if (!fs::exists(upload_dir)) {
        fs::create_directories(upload_dir);
    }

    svr.Post("/upload", [this](const httplib::Request& req, httplib::Response& res) {
        this->handle_file_upload(req, res);
    });
}

std::string UploadServer::get_file_size_str(size_t bytes) {
    std::ostringstream oss;
    if (bytes < 1024) {
        oss << bytes << " B";
    } else if (bytes < 1024 * 1024) {
        oss << std::fixed << std::setprecision(2) << (bytes / 1024.0) << " KB";
    } else {
        oss << std::fixed << std::setprecision(2) << (bytes / (1024.0 * 1024.0)) << " MB";
    }
    return oss.str();
}

bool UploadServer::on_upload_progress(size_t current, size_t total) {
    std::cout << "Upload progress: " << get_file_size_str(current) << " / " << get_file_size_str(total) << std::endl;
    return true;
}

bool UploadServer::save_file(const std::string& filename, const std::string& content) {
    if (content.size() > max_file_size) {
        return false;
    }

    std::string base_path = (fs::path(upload_dir) / filename).string();
    std::string final_path = base_path;

    int suffix = 1;
    while (fs::exists(final_path)) {
        fs::path p(base_path);
        std::string stem = p.stem().string();
        std::string ext = p.extension().string();
        final_path = (fs::path(upload_dir) / (stem + "_" + std::to_string(suffix) + ext)).string();
        suffix++;
    }

    std::string tmp_path = (fs::path(upload_dir) / ("tmp_" + filename)).string();
    int tmp_suffix = 1;
    while (fs::exists(tmp_path)) {
        fs::path p(filename);
        std::string stem = p.stem().string();
        std::string ext = p.extension().string();
        tmp_path = (fs::path(upload_dir) / ("tmp_" + stem + "_" + std::to_string(tmp_suffix) + ext)).string();
        tmp_suffix++;
    }

    {
        std::ofstream ofs(tmp_path, std::ios::binary);
        if (!ofs) {
            return false;
        }

        const size_t chunk_size = 1024;
        size_t total_size = content.size();
        size_t written = 0;

        while (written < total_size) {
            size_t to_write = std::min(chunk_size, total_size - written);
            ofs.write(content.data() + written, static_cast<std::streamsize>(to_write));
            if (!ofs) {
                fs::remove(tmp_path);
                return false;
            }
            written += to_write;
            on_upload_progress(written, total_size);
        }
    }

    try {
        fs::rename(tmp_path, final_path);
    } catch (...) {
        fs::remove(tmp_path);
        return false;
    }

    return true;
}

void UploadServer::handle_file_upload(const httplib::Request& req, httplib::Response& res) {
    res.set_header("Content-Type", "application/json");

    if (!req.is_multipart_form_data()) {
        res.status = 400;
        res.set_content(R"({"status":"error","message":"Content-Type must be multipart/form-data"})", "application/json");
        return;
    }

    auto file_it = req.form.files.find("file");
    if (file_it == req.form.files.end()) {
        res.status = 400;
        res.set_content(R"({"status":"error","message":"No file field found in form data"})", "application/json");
        return;
    }

    const auto& file = file_it->second;
    if (file.content.empty()) {
        res.status = 400;
        res.set_content(R"({"status":"error","message":"File content is empty"})", "application/json");
        return;
    }

    if (file.content.size() > max_file_size) {
        res.status = 413;
        res.set_content(R"({"status":"error","message":"File size exceeds maximum limit"})", "application/json");
        return;
    }

    std::string filename = file.filename;
    if (filename.empty()) {
        filename = "unnamed_file";
    }

    std::string base_path = (fs::path(upload_dir) / filename).string();
    std::string final_path = base_path;

    int suffix = 1;
    while (fs::exists(final_path)) {
        fs::path p(base_path);
        std::string stem = p.stem().string();
        std::string ext = p.extension().string();
        final_path = (fs::path(upload_dir) / (stem + "_" + std::to_string(suffix) + ext)).string();
        suffix++;
    }

    std::string tmp_path = (fs::path(upload_dir) / ("tmp_" + filename)).string();
    int tmp_suffix = 1;
    while (fs::exists(tmp_path)) {
        fs::path p(filename);
        std::string stem = p.stem().string();
        std::string ext = p.extension().string();
        tmp_path = (fs::path(upload_dir) / ("tmp_" + stem + "_" + std::to_string(tmp_suffix) + ext)).string();
        tmp_suffix++;
    }

    {
        std::ofstream ofs(tmp_path, std::ios::binary);
        if (!ofs) {
            res.status = 500;
            res.set_content(R"({"status":"error","message":"Failed to create file"})", "application/json");
            return;
        }

        const size_t chunk_size = 1024;
        size_t total_size = file.content.size();
        size_t written = 0;

        while (written < total_size) {
            size_t to_write = std::min(chunk_size, total_size - written);
            ofs.write(file.content.data() + written, static_cast<std::streamsize>(to_write));
            if (!ofs) {
                fs::remove(tmp_path);
                res.status = 500;
                res.set_content(R"({"status":"error","message":"Failed to write file"})", "application/json");
                return;
            }
            written += to_write;
            on_upload_progress(written, total_size);
        }
    }

    try {
        fs::rename(tmp_path, final_path);
    } catch (...) {
        fs::remove(tmp_path);
        res.status = 500;
        res.set_content(R"({"status":"error","message":"Failed to save file"})", "application/json");
        return;
    }

    std::string final_filename = fs::path(final_path).filename().string();
    std::string response_json = R"({"status":"success","path":"uploads/)" + final_filename + R"("})";
    res.set_content(response_json, "application/json");
}

void UploadServer::start(int port) {
    std::cout << "Starting upload server on port " << port << std::endl;
    std::cout << "Upload directory: " << upload_dir << std::endl;
    std::cout << "Max file size: " << get_file_size_str(max_file_size) << std::endl;
    svr.listen("0.0.0.0", port);
}

void UploadServer::stop() {
    svr.stop();
}

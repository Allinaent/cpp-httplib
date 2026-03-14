#include "file_upload_server.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

void handle_file_upload(const httplib::Request& req, httplib::Response& res,
                        const httplib::ContentReader& content_reader,
                        const std::string& upload_dir, size_t max_file_size);

namespace {

bool on_upload_progress(size_t received, size_t total) {
    if (received % 1024 == 0 || received == total) {
        std::cout << "Progress: " << received << "/" << total 
                  << " bytes (" << std::fixed << std::setprecision(1) 
                  << (total > 0 ? (100.0 * received / total) : 0.0) << "%)" << std::endl;
    }
    return true;
}

bool directory_exists(const std::string& path) {
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

bool file_exists(const std::string& path) {
    struct stat info;
    return stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode);
}

void ensure_directory(const std::string& path) {
    if (!directory_exists(path)) {
        mkdir(path.c_str(), 0755);
    }
}

std::string generate_unique_path(const std::string& upload_dir, const std::string& filename) {
    std::string filepath = upload_dir + "/" + filename;
    
    if (!file_exists(filepath)) {
        return filepath;
    }
    
    size_t dot_pos = filename.find_last_of('.');
    std::string base = filename;
    std::string ext;
    
    if (dot_pos != std::string::npos) {
        base = filename.substr(0, dot_pos);
        ext = filename.substr(dot_pos);
    }
    
    int counter = 1;
    while (true) {
        std::stringstream ss;
        ss << upload_dir << "/" << base << "_" << counter << ext;
        filepath = ss.str();
        if (!file_exists(filepath)) {
            return filepath;
        }
        counter++;
    }
}

}

UploadServer::UploadServer(const std::string& dir, size_t max_size)
    : upload_dir(dir), max_file_size(max_size) {
    ensure_directory(upload_dir);
}

void UploadServer::start(int port) {
    svr.Post("/upload", [this](const httplib::Request& req, httplib::Response& res,
                               const httplib::ContentReader& content_reader) {
        handle_file_upload(req, res, content_reader, upload_dir, max_file_size);
    });
    svr.listen("0.0.0.0", port);
}

void UploadServer::stop() {
    svr.stop();
}

bool UploadServer::save_file(const std::string& filename, const std::string& content) {
    if (filename.empty()) {
        return false;
    }
    
    std::string filepath = generate_unique_path(upload_dir, filename);
    std::string tmp_path = upload_dir + "/tmp_" + filename;
    
    {
        std::ofstream ofs(tmp_path, std::ios::binary);
        if (!ofs) {
            return false;
        }
        ofs.write(content.data(), content.size());
        if (!ofs) {
            ofs.close();
            unlink(tmp_path.c_str());
            return false;
        }
    }
    
    if (rename(tmp_path.c_str(), filepath.c_str()) != 0) {
        unlink(tmp_path.c_str());
        return false;
    }
    
    return true;
}

std::string UploadServer::get_file_size_str(size_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unit = 0;
    double size = static_cast<double>(bytes);
    
    while (size >= 1024.0 && unit < 4) {
        size /= 1024.0;
        unit++;
    }
    
    std::stringstream ss;
    ss << std::fixed << std::setprecision(2) << size << " " << units[unit];
    return ss.str();
}

void handle_file_upload(const httplib::Request& req, httplib::Response& res,
                        const httplib::ContentReader& content_reader,
                        const std::string& upload_dir, size_t max_file_size) {
    if (!req.is_multipart_form_data()) {
        res.set_content("{\"status\":\"error\",\"message\":\"Not multipart form data\"}", "application/json");
        return;
    }
    
    std::string file_content;
    std::string filename;
    size_t received = 0;
    size_t last_progress = 0;
    size_t total_expected = 0;
    bool has_file = false;
    bool file_too_large = false;
    
    auto it = req.headers.find("Content-Length");
    if (it != req.headers.end()) {
        try {
            total_expected = std::stoull(it->second);
        } catch (...) {}
    }
    
    bool success = content_reader(
        [&](const httplib::FormData& form_data) {
            if (!form_data.filename.empty()) {
                has_file = true;
                filename = form_data.filename;
                file_content.reserve(max_file_size > 0 ? max_file_size : 1024 * 1024);
            }
            return true;
        },
        [&](const char* data, size_t data_length) {
            if (!has_file) {
                return true;
            }
            
            if (file_content.size() + data_length > max_file_size) {
                file_too_large = true;
                return false;
            }
            
            file_content.append(data, data_length);
            received += data_length;
            
            if (received / 1024 > last_progress / 1024) {
                on_upload_progress(received, total_expected);
                last_progress = received;
            }
            
            return true;
        }
    );
    
    if (file_too_large) {
        res.status = 413;
        res.set_content("{\"status\":\"error\",\"message\":\"File too large\"}", "application/json");
        return;
    }
    
    if (!success) {
        if (res.status == 200) {
            res.set_content("{\"status\":\"error\",\"message\":\"Upload failed\"}", "application/json");
        }
        return;
    }
    
    if (filename.empty()) {
        res.set_content("{\"status\":\"error\",\"message\":\"No file uploaded\"}", "application/json");
        return;
    }
    
    if (file_content.size() > max_file_size) {
        res.status = 413;
        res.set_content("{\"status\":\"error\",\"message\":\"File too large\"}", "application/json");
        return;
    }
    
    on_upload_progress(file_content.size(), file_content.size());
    
    std::string filepath = generate_unique_path(upload_dir, filename);
    std::string tmp_path = upload_dir + "/tmp_" + filename;
    
    {
        std::ofstream ofs(tmp_path, std::ios::binary);
        if (!ofs) {
            res.set_content("{\"status\":\"error\",\"message\":\"Failed to save file\"}", "application/json");
            return;
        }
        ofs.write(file_content.data(), file_content.size());
        if (!ofs) {
            ofs.close();
            unlink(tmp_path.c_str());
            res.set_content("{\"status\":\"error\",\"message\":\"Failed to save file\"}", "application/json");
            return;
        }
    }
    
    if (rename(tmp_path.c_str(), filepath.c_str()) != 0) {
        unlink(tmp_path.c_str());
        res.set_content("{\"status\":\"error\",\"message\":\"Failed to save file\"}", "application/json");
        return;
    }
    
    std::string response = "{\"status\":\"success\",\"path\":\"" + filepath + "\"}";
    res.set_content(response, "application/json");
}

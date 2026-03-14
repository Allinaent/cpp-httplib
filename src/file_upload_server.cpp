#include "file_upload_server.h"
#include <fstream>
#include <iostream>
#include <sstream>
#include <iomanip>
#include <sys/stat.h>
#include <cstring>

UploadServer::UploadServer(const std::string& dir, size_t max_size)
    : upload_dir(dir), max_file_size(max_size) {
    mkdir(upload_dir.c_str(), 0755);
}

bool UploadServer::save_file(const std::string& filename, const std::string& content) {
    std::string filepath = upload_dir + "/" + filename;
    std::ofstream ofs(filepath, std::ios::binary);
    if (!ofs) {
        return false;
    }
    ofs << content;
    return ofs.good();
}

std::string UploadServer::get_file_size_str(size_t bytes) {
    const char* units[] = {"B", "KB", "MB", "GB"};
    int unit_index = 0;
    double size = static_cast<double>(bytes);
    
    while (size >= 1024.0 && unit_index < 3) {
        size /= 1024.0;
        unit_index++;
    }
    
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2) << size << " " << units[unit_index];
    return oss.str();
}

static std::string generate_unique_filename(const std::string& dir, const std::string& original_name) {
    std::string filepath = dir + "/" + original_name;
    struct stat buffer;
    
    if (stat(filepath.c_str(), &buffer) != 0) {
        return original_name;
    }
    
    size_t dot_pos = original_name.find_last_of('.');
    std::string name_part, ext_part;
    
    if (dot_pos != std::string::npos && dot_pos > 0) {
        name_part = original_name.substr(0, dot_pos);
        ext_part = original_name.substr(dot_pos);
    } else {
        name_part = original_name;
        ext_part = "";
    }
    
    int counter = 1;
    while (true) {
        std::string new_name = name_part + "_" + std::to_string(counter) + ext_part;
        filepath = dir + "/" + new_name;
        if (stat(filepath.c_str(), &buffer) != 0) {
            return new_name;
        }
        counter++;
    }
}

static void on_upload_progress(size_t received, size_t total) {
    std::cout << "Progress: " << received << "/" << total 
              << " (" << static_cast<int>(total > 0 ? (received * 100.0 / total) : 0) << "%)" 
              << std::endl;
}

static void handle_file_upload(const httplib::Request& req, httplib::Response& res,
                               const httplib::ContentReader& content_reader,
                               const std::string& upload_dir, size_t max_file_size) {
    if (!req.is_multipart_form_data()) {
        res.set_content(R"({"status":"error","message":"Content-Type must be multipart/form-data"})", "application/json");
        res.status = 400;
        return;
    }
    
    size_t content_length = req.get_header_value_u64("Content-Length", 0);
    size_t total_received = 0;
    size_t last_progress_report = 0;
    const size_t PROGRESS_INTERVAL = 1024;
    
    struct FileData {
        std::string filename;
        std::string content_type;
        std::string content;
    };
    
    std::vector<FileData> uploaded_files;
    FileData current_file;
    bool has_file = false;
    
    auto header_callback = [&](const httplib::FormData& part) -> bool {
        if (!part.filename.empty()) {
            current_file.filename = part.filename;
            current_file.content_type = part.content_type;
            current_file.content.clear();
            has_file = true;
        }
        return true;
    };
    
    auto content_callback = [&](const char* data, size_t data_length) -> bool {
        total_received += data_length;
        
        if (total_received - last_progress_report >= PROGRESS_INTERVAL) {
            on_upload_progress(total_received, content_length);
            last_progress_report = total_received;
        }
        
        if (has_file) {
            if (current_file.content.size() + data_length > max_file_size) {
                return false;
            }
            current_file.content.append(data, data_length);
        }
        
        return true;
    };
    
    bool success = content_reader(header_callback, content_callback);
    
    if (total_received > last_progress_report) {
        on_upload_progress(total_received, content_length);
    }
    
    if (!success) {
        res.set_content(R"({"status":"error","message":"Failed to parse multipart data or file too large"})", "application/json");
        res.status = 400;
        return;
    }
    
    if (!has_file || current_file.filename.empty()) {
        res.set_content(R"({"status":"error","message":"No file uploaded"})", "application/json");
        res.status = 400;
        return;
    }
    
    if (current_file.content.size() > max_file_size) {
        res.set_content(R"({"status":"error","message":"File size exceeds maximum allowed"})", "application/json");
        res.status = 413;
        return;
    }
    
    std::string unique_filename = generate_unique_filename(upload_dir, current_file.filename);
    std::string filepath = upload_dir + "/" + unique_filename;
    
    std::string tmp_filepath = upload_dir + "/tmp_" + unique_filename;
    {
        std::ofstream ofs(tmp_filepath, std::ios::binary);
        if (!ofs) {
            res.set_content(R"({"status":"error","message":"Failed to create temporary file"})", "application/json");
            res.status = 500;
            return;
        }
        ofs << current_file.content;
        if (!ofs.good()) {
            res.set_content(R"({"status":"error","message":"Failed to write file"})", "application/json");
            res.status = 500;
            return;
        }
    }
    
    if (std::rename(tmp_filepath.c_str(), filepath.c_str()) != 0) {
        std::remove(tmp_filepath.c_str());
        res.set_content(R"({"status":"error","message":"Failed to save file"})", "application/json");
        res.status = 500;
        return;
    }
    
    std::string response = R"({"status":"success","path":")" + filepath + R"("})";
    res.set_content(response, "application/json");
    res.status = 200;
}

void UploadServer::start(int port) {
    svr.Post("/upload", [this](const httplib::Request& req, httplib::Response& res,
                               const httplib::ContentReader& content_reader) {
        handle_file_upload(req, res, content_reader, upload_dir, max_file_size);
    });
    
    svr.set_payload_max_length(max_file_size + 1024 * 1024);
    
    std::cout << "Upload server starting on port " << port << std::endl;
    std::cout << "Upload directory: " << upload_dir << std::endl;
    std::cout << "Max file size: " << get_file_size_str(max_file_size) << std::endl;
    
    if (!svr.listen("0.0.0.0", port)) {
        std::cerr << "Failed to start server on port " << port << std::endl;
    }
}

void UploadServer::stop() {
    svr.stop();
    std::cout << "Upload server stopped" << std::endl;
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cout << "Usage: " << argv[0] << " <port> [upload_dir] [max_file_size_mb]" << std::endl;
        std::cout << "Example: " << argv[0] << " 8080 ./uploads 100" << std::endl;
        return 1;
    }
    
    int port = std::stoi(argv[1]);
    std::string upload_dir = (argc > 2) ? argv[2] : "./uploads";
    size_t max_file_size = (argc > 3) ? std::stoull(argv[3]) * 1024 * 1024 : 100 * 1024 * 1024;
    
    UploadServer server(upload_dir, max_file_size);
    server.start(port);
    
    return 0;
}
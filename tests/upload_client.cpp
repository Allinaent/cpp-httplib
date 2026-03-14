#include <iostream>
#include <fstream>
#include <sstream>
#include <vector>
#include <cstring>
#include "../httplib.h"

std::string read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Cannot open file: " + path);
    }
    std::ostringstream oss;
    oss << file.rdbuf();
    return oss.str();
}

bool upload_file(const std::string& server_host, int server_port,
                 const std::string& file_path, const std::string& field_name = "file") {
    try {
        std::string file_content = read_file(file_path);
        std::string filename = file_path.substr(file_path.find_last_of("/\\") + 1);

        httplib::Client cli(server_host, server_port);

        httplib::UploadFormDataItems items;
        httplib::UploadFormData item;
        item.name = field_name;
        item.content = file_content;
        item.filename = filename;
        item.content_type = "application/octet-stream";
        items.push_back(item);

        std::cout << "Uploading file: " << filename << std::endl;
        std::cout << "File size: " << file_content.size() << " bytes" << std::endl;

        auto res = cli.Post("/upload", items);

        if (res) {
            std::cout << "Response status: " << res->status << std::endl;
            std::cout << "Response body: " << res->body << std::endl;
            return res->status == 200;
        } else {
            std::cerr << "Upload failed: " << httplib::to_string(res.error()) << std::endl;
            return false;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return false;
    }
}

bool test_upload_with_progress(const std::string& server_host, int server_port,
                                const std::string& file_path) {
    try {
        std::string file_content = read_file(file_path);
        std::string filename = file_path.substr(file_path.find_last_of("/\\") + 1);

        httplib::Client cli(server_host, server_port);

        httplib::UploadFormDataItems items;
        httplib::UploadFormData item;
        item.name = "file";
        item.content = file_content;
        item.filename = filename;
        item.content_type = "application/octet-stream";
        items.push_back(item);

        std::cout << "\n=== Testing upload with progress ===" << std::endl;
        std::cout << "Uploading file: " << filename << std::endl;
        std::cout << "File size: " << file_content.size() << " bytes" << std::endl;

        size_t last_progress = 0;
        auto progress_callback = [&last_progress](size_t current, size_t total) -> bool {
            if (total > 0) {
                int percent = static_cast<int>((current * 100) / total);
                if (current - last_progress >= 1024 || current == total) {
                    std::cout << "Client progress: " << current << "/" << total
                              << " bytes (" << percent << "%)" << std::endl;
                    last_progress = current;
                }
            }
            return true;
        };

        auto res = cli.Post("/upload", items, progress_callback);

        if (res) {
            std::cout << "Response status: " << res->status << std::endl;
            std::cout << "Response body: " << res->body << std::endl;
            return res->status == 200;
        } else {
            std::cerr << "Upload failed: " << httplib::to_string(res.error()) << std::endl;
            return false;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return false;
    }
}

void print_usage(const char* program) {
    std::cout << "Usage: " << program << " <server_host> <server_port> <file_path> [options]" << std::endl;
    std::cout << "Options:" << std::endl;
    std::cout << "  --progress    Show upload progress" << std::endl;
    std::cout << "  --help        Show this help message" << std::endl;
    std::cout << std::endl;
    std::cout << "Example:" << std::endl;
    std::cout << "  " << program << " localhost 8080 /path/to/file.txt" << std::endl;
    std::cout << "  " << program << " localhost 8080 /path/to/file.txt --progress" << std::endl;
}

int main(int argc, char* argv[]) {
    if (argc < 4) {
        print_usage(argv[0]);
        return 1;
    }

    std::string server_host = argv[1];
    int server_port = std::stoi(argv[2]);
    std::string file_path = argv[3];

    bool use_progress = false;
    for (int i = 4; i < argc; i++) {
        if (std::strcmp(argv[i], "--progress") == 0) {
            use_progress = true;
        } else if (std::strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
    }

    std::cout << "=== File Upload Client ===" << std::endl;
    std::cout << "Server: " << server_host << ":" << server_port << std::endl;
    std::cout << "File: " << file_path << std::endl;
    std::cout << std::endl;

    bool success;
    if (use_progress) {
        success = test_upload_with_progress(server_host, server_port, file_path);
    } else {
        success = upload_file(server_host, server_port, file_path);
    }

    return success ? 0 : 1;
}

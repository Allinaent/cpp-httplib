#include <httplib.h>
#include <iostream>
#include <fstream>
#include <string>

void print_usage(const char* program) {
    std::cout << "Usage: " << program << " <server_url> <file_path> [field_name]" << std::endl;
    std::cout << "Example: " << program << " http://localhost:8080 /path/to/file.txt file" << std::endl;
}

std::string get_filename(const std::string& path) {
    size_t pos = path.find_last_of("/\\");
    if (pos != std::string::npos) {
        return path.substr(pos + 1);
    }
    return path;
}

bool read_file_content(const std::string& filepath, std::string& content) {
    std::ifstream ifs(filepath, std::ios::binary);
    if (!ifs) {
        return false;
    }
    
    ifs.seekg(0, std::ios::end);
    size_t size = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    
    content.resize(size);
    ifs.read(&content[0], static_cast<std::streamsize>(size));
    
    return ifs.good() || ifs.eof();
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        print_usage(argv[0]);
        return 1;
    }
    
    std::string server_url = argv[1];
    std::string file_path = argv[2];
    std::string field_name = (argc > 3) ? argv[3] : "file";
    
    std::string file_content;
    if (!read_file_content(file_path, file_content)) {
        std::cerr << "Error: Cannot read file: " << file_path << std::endl;
        return 1;
    }
    
    std::string filename = get_filename(file_path);
    
    std::cout << "Uploading file: " << filename << std::endl;
    std::cout << "File size: " << file_content.size() << " bytes" << std::endl;
    std::cout << "Server: " << server_url << std::endl;
    std::cout << "Field name: " << field_name << std::endl;
    std::cout << std::endl;
    
    httplib::Client cli(server_url);
    cli.set_connection_timeout(std::chrono::seconds(30));
    cli.set_read_timeout(std::chrono::seconds(300));
    cli.set_write_timeout(std::chrono::seconds(300));
    
    httplib::UploadFormDataItems items = {
        {field_name, file_content, filename, "application/octet-stream"}
    };
    
    size_t last_progress = 0;
    auto progress_callback = [&last_progress, &file_content](uint64_t current, uint64_t total) -> bool {
        const size_t PROGRESS_INTERVAL = 1024;
        
        if (current - last_progress >= PROGRESS_INTERVAL || current == total) {
            int percent = static_cast<int>(total > 0 ? (current * 100.0 / total) : 0);
            std::cout << "\rUpload progress: " << current << "/" << total 
                      << " bytes (" << percent << "%)" << std::flush;
            last_progress = current;
        }
        return true;
    };
    
    auto res = cli.Post("/upload", items, progress_callback);
    
    std::cout << std::endl << std::endl;
    
    if (res) {
        std::cout << "Response status: " << res->status << std::endl;
        std::cout << "Response body: " << res->body << std::endl;
        
        if (res->status == 200) {
            std::cout << std::endl << "File uploaded successfully!" << std::endl;
            return 0;
        } else {
            std::cout << std::endl << "Upload failed!" << std::endl;
            return 1;
        }
    } else {
        std::cerr << "Error: " << httplib::to_string(res.error()) << std::endl;
        return 1;
    }
}
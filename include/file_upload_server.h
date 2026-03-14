#ifndef FILE_UPLOAD_SERVER_H
#define FILE_UPLOAD_SERVER_H

#include <string>
#include <functional>
#include "../httplib.h"

class UploadServer {
private:
    httplib::Server svr;
    std::string upload_dir;
    size_t max_file_size;

    bool save_file(const std::string& filename, const std::string& content);
    std::string get_file_size_str(size_t bytes);
    void handle_file_upload(const httplib::Request& req, httplib::Response& res);
    bool on_upload_progress(size_t current, size_t total);

public:
    UploadServer(const std::string& dir, size_t max_size);
    void start(int port);
    void stop();
};

#endif // FILE_UPLOAD_SERVER_H

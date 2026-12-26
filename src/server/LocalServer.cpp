#include "LocalProtocol.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <netinet/in.h>
#include <sstream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

namespace {
    struct Request {
        std::string method;
        std::string path;
        std::map<std::string, std::string> headers;
        std::string body;
    };

    std::string lower(std::string text) {
        for (char& character : text) {
            if (character >= 'A' && character <= 'Z') {
                character = static_cast<char>(character - 'A' + 'a');
            }
        }
        return text;
    }

    std::string trim(std::string text) {
        size_t first = text.find_first_not_of(" \t");
        size_t last = text.find_last_not_of(" \t");
        return first == std::string::npos ? "" : text.substr(first, last - first + 1);
    }

    Request readRequest(int socket) {
        std::string data;
        char buffer[4096];
        size_t boundary = std::string::npos;
        while ((boundary = data.find("\r\n\r\n")) == std::string::npos) {
            ssize_t count = recv(socket, buffer, sizeof(buffer), 0);
            if (count <= 0) {
                throw std::invalid_argument("Incomplete HTTP request");
            }
            data.append(buffer, static_cast<size_t>(count));
            if (data.size() > 8192) {
                throw std::invalid_argument("HTTP headers are too large");
            }
        }
        std::istringstream header(data.substr(0, boundary));
        Request request;
        std::string version;
        if (!(header >> request.method >> request.path >> version) ||
            version != "HTTP/1.1") {
            throw std::invalid_argument("Invalid HTTP request line");
        }
        std::string line;
        std::getline(header, line);
        while (std::getline(header, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            size_t colon = line.find(':');
            if (colon == std::string::npos) {
                throw std::invalid_argument("Invalid HTTP header");
            }
            std::string name = lower(trim(line.substr(0, colon)));
            if (request.headers.count(name) > 0) {
                throw std::invalid_argument("Duplicate HTTP header");
            }
            request.headers[name] = trim(line.substr(colon + 1));
        }
        size_t length = 0;
        if (request.headers.count("transfer-encoding") > 0) {
            throw std::invalid_argument("Transfer encoding is unsupported");
        }
        if (request.headers.count("content-length") > 0) {
            const std::string& stated = request.headers.at("content-length");
            size_t used = 0;
            unsigned long parsed = std::stoul(stated, &used);
            if (used != stated.size() || parsed > 2048) {
                throw std::invalid_argument("Invalid body length");
            }
            length = static_cast<size_t>(parsed);
        }
        request.body = data.substr(boundary + 4);
        if (request.body.size() > length) {
            throw std::invalid_argument("Unexpected request body");
        }
        while (request.body.size() < length) {
            ssize_t count = recv(socket, buffer,
                                 std::min(sizeof(buffer), length - request.body.size()), 0);
            if (count <= 0) {
                throw std::invalid_argument("Incomplete request body");
            }
            request.body.append(buffer, static_cast<size_t>(count));
        }
        return request;
    }

    std::string decodeFormValue(const std::string& value) {
        std::string result;
        for (size_t index = 0; index < value.size(); ++index) {
            if (value[index] == '+') {
                result += ' ';
            } else if (value[index] == '%') {
                if (index + 2 >= value.size()) {
                    throw std::invalid_argument("Invalid form encoding");
                }
                int code = 0;
                for (int offset = 1; offset <= 2; ++offset) {
                    char digit = value[index + offset];
                    code *= 16;
                    if (digit >= '0' && digit <= '9') code += digit - '0';
                    else if (digit >= 'a' && digit <= 'f') code += digit - 'a' + 10;
                    else if (digit >= 'A' && digit <= 'F') code += digit - 'A' + 10;
                    else throw std::invalid_argument("Invalid form encoding");
                }
                result += static_cast<char>(code);
                index += 2;
            } else {
                result += value[index];
            }
        }
        return result;
    }

    std::map<std::string, std::string> formFields(const std::string& body) {
        std::map<std::string, std::string> fields;
        size_t start = 0;
        while (start < body.size()) {
            size_t end = body.find('&', start);
            if (end == std::string::npos) end = body.size();
            size_t equal = body.find('=', start);
            if (equal == std::string::npos || equal >= end) {
                throw std::invalid_argument("Invalid action form");
            }
            std::string key = decodeFormValue(body.substr(start, equal - start));
            if (fields.count(key) > 0) {
                throw std::invalid_argument("Duplicate action field");
            }
            fields[key] = decodeFormValue(body.substr(equal + 1, end - equal - 1));
            start = end + 1;
        }
        return fields;
    }

    std::uint64_t number(const std::string& text) {
        if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos) {
            throw std::invalid_argument("Invalid action number");
        }
        size_t used = 0;
        unsigned long long parsed = std::stoull(text, &used);
        if (used != text.size()) {
            throw std::invalid_argument("Invalid action number");
        }
        return parsed;
    }

    std::string mimeType(const std::filesystem::path& path) {
        std::string extension = path.extension().string();
        if (extension == ".html") return "text/html; charset=utf-8";
        if (extension == ".js") return "text/javascript; charset=utf-8";
        if (extension == ".css") return "text/css; charset=utf-8";
        if (extension == ".svg") return "image/svg+xml";
        if (extension == ".png") return "image/png";
        return "application/octet-stream";
    }

    struct Reply {
        int status;
        std::string contentType;
        std::string body;
    };

    Reply route(const Request& request, riichi::local::TableRegistry& tables,
                const std::filesystem::path& webRoot) {
        if (request.path == "/api/join" && request.method == "POST") {
            if (request.headers.count("content-type") == 0 ||
                request.headers.at("content-type") != "application/x-www-form-urlencoded") {
                return {415, "application/json; charset=utf-8",
                        "{\"error\":\"Expected form content type\"}"};
            }
            std::map<std::string, std::string> fields = formFields(request.body);
            if (fields.size() != 2 || fields.count("tableCode") == 0 ||
                fields.count("name") == 0) {
                throw std::invalid_argument("Invalid join fields");
            }
            riichi::local::Response response = tables.join(fields.at("tableCode"),
                                                            fields.at("name"));
            return {response.status, "application/json; charset=utf-8", response.body};
        }
        if (request.path == "/api/state" && request.method == "GET") {
            std::string code = request.headers.count("x-seat-code") > 0
                                   ? request.headers.at("x-seat-code") : "";
            riichi::local::Response response = tables.snapshot(code);
            return {response.status, "application/json; charset=utf-8", response.body};
        }
        if (request.path == "/api/reconnect" && request.method == "POST") {
            std::string code = request.headers.count("x-seat-code") > 0
                                   ? request.headers.at("x-seat-code") : "";
            riichi::local::Response response = tables.reconnect(code);
            return {response.status, "application/json; charset=utf-8", response.body};
        }
        if (request.path == "/api/start" && request.method == "POST") {
            std::string code = request.headers.count("x-seat-code") > 0
                                   ? request.headers.at("x-seat-code") : "";
            riichi::local::Response response = tables.start(code);
            return {response.status, "application/json; charset=utf-8", response.body};
        }
        if (request.path == "/api/automation" && request.method == "POST") {
            if (request.headers.count("content-type") == 0 ||
                request.headers.at("content-type") != "application/x-www-form-urlencoded") {
                return {415, "application/json; charset=utf-8",
                        "{\"error\":\"Expected form content type\"}"};
            }
            std::map<std::string, std::string> fields = formFields(request.body);
            if (fields.size() != 2 || fields.count("autoWin") == 0 ||
                fields.count("autoDeclineCalls") == 0 ||
                (fields.at("autoWin") != "true" && fields.at("autoWin") != "false") ||
                (fields.at("autoDeclineCalls") != "true" &&
                 fields.at("autoDeclineCalls") != "false")) {
                throw std::invalid_argument("Invalid automation settings");
            }
            std::string code = request.headers.count("x-seat-code") > 0
                                   ? request.headers.at("x-seat-code") : "";
            riichi::local::Response response = tables.setAutomation(
                code, fields.at("autoWin") == "true",
                fields.at("autoDeclineCalls") == "true");
            return {response.status, "application/json; charset=utf-8", response.body};
        }
        if (request.path == "/api/action" && request.method == "POST") {
            if (request.headers.count("content-type") == 0 ||
                request.headers.at("content-type") != "application/x-www-form-urlencoded") {
                return {415, "application/json; charset=utf-8",
                        "{\"error\":\"Expected form content type\"}"};
            }
            std::map<std::string, std::string> fields = formFields(request.body);
            if (fields.size() != 3 || fields.count("version") == 0 ||
                fields.count("requestId") == 0 || fields.count("actionId") == 0) {
                throw std::invalid_argument("Invalid action fields");
            }
            std::string code = request.headers.count("x-seat-code") > 0
                                   ? request.headers.at("x-seat-code") : "";
            riichi::local::Response response = tables.submit(
                code, number(fields.at("version")), fields.at("requestId"),
                number(fields.at("actionId")));
            return {response.status, "application/json; charset=utf-8", response.body};
        }
        if (request.method != "GET" || request.path.empty() || request.path[0] != '/' ||
            (request.path.size() > 1 && request.path[1] == '/') ||
            request.path.find("..") != std::string::npos ||
            request.path.find('%') != std::string::npos ||
            request.path.find('?') != std::string::npos) {
            return {404, "text/plain; charset=utf-8", "Not found"};
        }
        std::filesystem::path file = webRoot / request.path.substr(1);
        if (request.path == "/") {
            file = webRoot / "index.html";
        }
        if (!std::filesystem::is_regular_file(file)) {
            return {404, "text/plain; charset=utf-8", "Build the web client first"};
        }
        if (std::filesystem::file_size(file) > 5 * 1024 * 1024) {
            return {404, "text/plain; charset=utf-8", "Not found"};
        }
        std::ifstream input(file, std::ios::binary);
        std::string body((std::istreambuf_iterator<char>(input)),
                         std::istreambuf_iterator<char>());
        return {200, mimeType(file), std::move(body)};
    }

    void sendReply(int socket, const Reply& reply) {
        const char* reason = reply.status == 200 ? "OK" : reply.status == 400 ? "Bad Request" :
                             reply.status == 401 ? "Unauthorized" :
                             reply.status == 403 ? "Forbidden" :
                             reply.status == 404 ? "Not Found" :
                             reply.status == 409 ? "Conflict" :
                             reply.status == 415 ? "Unsupported Media Type" : "Error";
        std::ostringstream header;
        header << "HTTP/1.1 " << reply.status << ' ' << reason << "\r\n"
               << "Content-Type: " << reply.contentType << "\r\n"
               << "Content-Length: " << reply.body.size() << "\r\n"
               << "Cache-Control: no-store\r\n"
               << "X-Content-Type-Options: nosniff\r\n"
               << "X-Frame-Options: DENY\r\n"
               << "Content-Security-Policy: default-src 'self'; script-src 'self'; "
                  "style-src 'self'; connect-src 'self'\r\n"
               << "Connection: close\r\n\r\n";
        std::string response = header.str() + reply.body;
        size_t sent = 0;
        while (sent < response.size()) {
            ssize_t count = send(socket, response.data() + sent, response.size() - sent, 0);
            if (count <= 0) break;
            sent += static_cast<size_t>(count);
        }
    }
} // namespace

int main(int argc, char** argv) {
    try {
        int port = 8080;
        std::filesystem::path webRoot = "build/web";
        for (int index = 1; index < argc; ++index) {
            std::string argument = argv[index];
            if (argument.rfind("--port=", 0) == 0) {
                std::uint64_t requested = number(argument.substr(7));
                if (requested > 65535) {
                    throw std::invalid_argument("Port must be between 0 and 65535");
                }
                port = static_cast<int>(requested);
            } else if (argument.rfind("--web-root=", 0) == 0) {
                webRoot = argument.substr(11);
            } else {
                throw std::invalid_argument("Unknown argument: " + argument);
            }
        }
        std::signal(SIGPIPE, SIG_IGN);
        int listener = socket(AF_INET, SOCK_STREAM, 0);
        if (listener < 0) throw std::runtime_error("Unable to create socket");
        int reuse = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = htons(static_cast<uint16_t>(port));
        if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
            listen(listener, 16) != 0) {
            throw std::runtime_error("Unable to listen on localhost port " +
                                     std::to_string(port) + ": " + std::strerror(errno));
        }
        socklen_t addressSize = sizeof(address);
        if (getsockname(listener, reinterpret_cast<sockaddr*>(&address), &addressSize) != 0) {
            throw std::runtime_error("Unable to read bound port");
        }
        riichi::local::TableRegistry tables;
        std::cout << "Open http://localhost:" << ntohs(address.sin_port) << "/\n";
        std::cout << std::flush;
        for (;;) {
            int client = accept(listener, nullptr, nullptr);
            if (client < 0) {
                if (errno == EINTR) continue;
                throw std::runtime_error("Unable to accept connection");
            }
            timeval timeout{3, 0};
            setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
            setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
            try {
                Request request = readRequest(client);
                sendReply(client, route(request, tables, webRoot));
            } catch (const std::exception&) {
                sendReply(client, {400, "application/json; charset=utf-8",
                                   "{\"error\":\"Invalid request\"}"});
            }
            close(client);
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

#include "http_handler.h"
#include <sstream>
#include <algorithm>
#include <iomanip>

namespace hcs {

// ==================== HttpRequest ====================

void HttpRequest::parseQueryParams() {
    size_t pos = path.find('?');
    if (pos == std::string::npos) {
        return;
    }
    
    std::string queryString = path.substr(pos + 1);
    path = path.substr(0, pos);
    
    std::istringstream stream(queryString);
    std::string pair;
    
    while (std::getline(stream, pair, '&')) {
        size_t eq = pair.find('=');
        if (eq != std::string::npos) {
            std::string key = urlDecode(pair.substr(0, eq));
            std::string value = urlDecode(pair.substr(eq + 1));
            queryParams[key] = value;
        }
    }
}

std::string HttpRequest::getHeader(const std::string& name) const {
    auto it = headers.find(name);
    if (it != headers.end()) {
        return it->second;
    }
    return "";
}

std::string HttpRequest::getParam(const std::string& name) const {
    auto it = queryParams.find(name);
    if (it != queryParams.end()) {
        return it->second;
    }
    return "";
}

// ==================== HttpResponse ====================

void HttpResponse::setContentType(const std::string& type) {
    headers["Content-Type"] = type;
}

void HttpResponse::setJson(const std::string& json) {
    setContentType("application/json; charset=utf-8");
    body = json;
}

void HttpResponse::setHtml(const std::string& html) {
    setContentType("text/html; charset=utf-8");
    body = html;
}

std::string HttpResponse::toString() const {
    std::ostringstream ss;
    
    // 状态行
    ss << "HTTP/1.1 " << static_cast<int>(status) << " ";
    switch (status) {
        case HttpStatus::OK: ss << "OK"; break;
        case HttpStatus::CREATED: ss << "Created"; break;
        case HttpStatus::NO_CONTENT: ss << "No Content"; break;
        case HttpStatus::BAD_REQUEST: ss << "Bad Request"; break;
        case HttpStatus::NOT_FOUND: ss << "Not Found"; break;
        case HttpStatus::METHOD_NOT_ALLOWED: ss << "Method Not Allowed"; break;
        case HttpStatus::INTERNAL_SERVER_ERROR: ss << "Internal Server Error"; break;
        default: ss << "Unknown"; break;
    }
    ss << "\r\n";
    
    // 必要头部
    ss << "Server: HCS/1.0\r\n";
    ss << "Connection: keep-alive\r\n";
    ss << "Access-Control-Allow-Origin: *\r\n";
    ss << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n";
    ss << "Access-Control-Allow-Headers: Content-Type\r\n";
    
    // 自定义头部
    for (const auto& header : headers) {
        ss << header.first << ": " << header.second << "\r\n";
    }
    
    // Content-Length
    ss << "Content-Length: " << body.size() << "\r\n";
    
    // 空行
    ss << "\r\n";
    
    // 响应体
    ss << body;
    
    return ss.str();
}

// ==================== HttpHandler ====================

HttpHandler::HttpHandler() {
    LOG_INFO("HttpHandler created");
}

void HttpHandler::route(HttpMethod method, const std::string& path, RouteHandler handler) {
    routes_[method][path] = std::move(handler);
    LOG_DEBUG("Route registered: " + methodToString(method) + " " + path);
}

void HttpHandler::get(const std::string& path, RouteHandler handler) {
    route(HttpMethod::GET, path, std::move(handler));
}

void HttpHandler::post(const std::string& path, RouteHandler handler) {
    route(HttpMethod::POST, path, std::move(handler));
}

bool HttpHandler::parseRequest(const std::string& data, HttpRequest& request) {
    std::istringstream stream(data);
    std::string line;
    
    // 解析请求行
    if (!std::getline(stream, line)) {
        return false;
    }
    
    // 移除 \r
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    
    std::istringstream requestLine(line);
    std::string methodStr;
    requestLine >> methodStr >> request.path >> request.version;
    
    if (methodStr.empty() || request.path.empty()) {
        return false;
    }
    
    request.method = stringToMethod(methodStr);
    
    // 解析查询参数
    request.parseQueryParams();
    
    // 解析头部
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        
        if (line.empty()) {
            break;  // 头部结束
        }
        
        size_t pos = line.find(':');
        if (pos != std::string::npos) {
            std::string name = line.substr(0, pos);
            std::string value = line.substr(pos + 1);
            
            // 去除前导空格
            size_t start = value.find_first_not_of(' ');
            if (start != std::string::npos) {
                value = value.substr(start);
            }
            
            request.headers[name] = value;
        }
    }
    
    // 解析请求体
    std::string contentLengthStr = request.getHeader("Content-Length");
    if (!contentLengthStr.empty()) {
        size_t contentLength = std::stoul(contentLengthStr);
        if (contentLength > 0) {
            request.body.resize(contentLength);
            stream.read(&request.body[0], contentLength);
        }
    }
    
    return true;
}

void HttpHandler::handleRequest(const HttpRequest& request, HttpResponse& response) {
    // 处理 OPTIONS 请求（CORS 预检）
    if (request.method == HttpMethod::OPTIONS) {
        response.status = HttpStatus::NO_CONTENT;
        return;
    }
    
    // 查找路由
    auto methodIt = routes_.find(request.method);
    if (methodIt != routes_.end()) {
        auto pathIt = methodIt->second.find(request.path);
        if (pathIt != methodIt->second.end()) {
            try {
                pathIt->second(request, response);
                return;
            } catch (const std::exception& e) {
                LOG_ERROR("Handler exception: " + std::string(e.what()));
                response.status = HttpStatus::INTERNAL_SERVER_ERROR;
                response.setJson("{\"error\":\"Internal server error\"}");
                return;
            }
        }
    }
    
    // 未找到路由
    response.status = HttpStatus::NOT_FOUND;
    response.setJson("{\"error\":\"Not found\",\"path\":\"" + request.path + "\"}");
}

std::string HttpHandler::process(ConnectionPtr conn) {
    HttpRequest request;
    HttpResponse response;
    
    if (!parseRequest(conn->getReadBuffer(), request)) {
        response.status = HttpStatus::BAD_REQUEST;
        response.setJson("{\"error\":\"Bad request\"}");
        return response.toString();
    }
    
    handleRequest(request, response);
    
    LOG_DEBUG("HTTP " + methodToString(request.method) + " " + request.path + 
              " -> " + std::to_string(static_cast<int>(response.status)));
    
    return response.toString();
}

HttpMethod HttpHandler::stringToMethod(const std::string& method) {
    if (method == "GET") return HttpMethod::GET;
    if (method == "POST") return HttpMethod::POST;
    if (method == "PUT") return HttpMethod::PUT;
    if (method == "DELETE") return HttpMethod::DELETE;
    if (method == "OPTIONS") return HttpMethod::OPTIONS;
    if (method == "HEAD") return HttpMethod::HEAD;
    return HttpMethod::UNKNOWN;
}

std::string HttpHandler::methodToString(HttpMethod method) {
    switch (method) {
        case HttpMethod::GET: return "GET";
        case HttpMethod::POST: return "POST";
        case HttpMethod::PUT: return "PUT";
        case HttpMethod::DELETE: return "DELETE";
        case HttpMethod::OPTIONS: return "OPTIONS";
        case HttpMethod::HEAD: return "HEAD";
        default: return "UNKNOWN";
    }
}

// ==================== URL 解码 ====================

std::string urlDecode(const std::string& str) {
    std::string result;
    result.reserve(str.size());
    
    for (size_t i = 0; i < str.size(); ++i) {
        if (str[i] == '%' && i + 2 < str.size()) {
            int value;
            std::istringstream is(str.substr(i + 1, 2));
            if (is >> std::hex >> value) {
                result += static_cast<char>(value);
                i += 2;
            } else {
                result += str[i];
            }
        } else if (str[i] == '+') {
            result += ' ';
        } else {
            result += str[i];
        }
    }
    
    return result;
}

// ==================== JsonBuilder ====================

JsonBuilder& JsonBuilder::add(const std::string& key, const std::string& value) {
    std::string escaped;
    for (char c : value) {
        switch (c) {
            case '"': escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default: escaped += c; break;
        }
    }
    items_.emplace_back(key, "\"" + escaped + "\"");
    return *this;
}

JsonBuilder& JsonBuilder::add(const std::string& key, int64_t value) {
    items_.emplace_back(key, std::to_string(value));
    return *this;
}

JsonBuilder& JsonBuilder::add(const std::string& key, double value) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2) << value;
    items_.emplace_back(key, ss.str());
    return *this;
}

JsonBuilder& JsonBuilder::add(const std::string& key, bool value) {
    items_.emplace_back(key, value ? "true" : "false");
    return *this;
}

JsonBuilder& JsonBuilder::addObject(const std::string& key, const std::string& json) {
    items_.emplace_back(key, json);
    return *this;
}

JsonBuilder& JsonBuilder::addArray(const std::string& key, const std::string& json) {
    items_.emplace_back(key, json);
    return *this;
}

std::string JsonBuilder::build() const {
    std::ostringstream ss;
    ss << "{";
    
    for (size_t i = 0; i < items_.size(); ++i) {
        if (i > 0) ss << ",";
        ss << "\"" << items_[i].first << "\":" << items_[i].second;
    }
    
    ss << "}";
    return ss.str();
}

} // namespace hcs

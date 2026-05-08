#ifndef HTTP_HANDLER_H
#define HTTP_HANDLER_H

#include <string>
#include <unordered_map>
#include <functional>
#include <memory>
#include "connection.h"
#include "logger.h"

namespace hcs {

/**
 * HTTP 方法
 */
enum class HttpMethod {
    GET,
    POST,
    PUT,
    DELETE,
    OPTIONS,
    HEAD,
    UNKNOWN
};

/**
 * HTTP 状态码
 */
enum class HttpStatus {
    OK = 200,
    CREATED = 201,
    NO_CONTENT = 204,
    BAD_REQUEST = 400,
    NOT_FOUND = 404,
    METHOD_NOT_ALLOWED = 405,
    INTERNAL_SERVER_ERROR = 500
};

/**
 * HTTP 请求
 */
struct HttpRequest {
    HttpMethod method;
    std::string path;
    std::string version;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    std::unordered_map<std::string, std::string> queryParams;
    
    // 解析查询参数
    void parseQueryParams();
    
    // 获取头部
    std::string getHeader(const std::string& name) const;
    
    // 获取查询参数
    std::string getParam(const std::string& name) const;
};

/**
 * HTTP 响应
 */
struct HttpResponse {
    HttpStatus status = HttpStatus::OK;
    std::unordered_map<std::string, std::string> headers;
    std::string body;
    
    // 设置内容类型
    void setContentType(const std::string& type);
    
    // 设置 JSON 响应
    void setJson(const std::string& json);
    
    // 设置 HTML 响应
    void setHtml(const std::string& html);
    
    // 生成响应字符串
    std::string toString() const;
};

/**
 * 路由回调类型
 */
using RouteHandler = std::function<void(const HttpRequest&, HttpResponse&)>;

/**
 * HTTP 处理器
 */
class HttpHandler {
public:
    HttpHandler();
    ~HttpHandler() = default;
    
    /**
     * 注册路由
     * @param method HTTP方法
     * @param path 路径
     * @param handler 处理函数
     */
    void route(HttpMethod method, const std::string& path, RouteHandler handler);
    
    // 便捷方法
    void get(const std::string& path, RouteHandler handler);
    void post(const std::string& path, RouteHandler handler);
    
    /**
     * 解析 HTTP 请求
     * @param data 原始数据
     * @param request 输出请求对象
     * @return 是否解析成功
     */
    bool parseRequest(const std::string& data, HttpRequest& request);
    
    /**
     * 处理请求
     * @param request 请求
     * @param response 响应
     */
    void handleRequest(const HttpRequest& request, HttpResponse& response);
    
    /**
     * 处理连接数据
     * @param conn 连接
     * @return 响应字符串
     */
    std::string process(ConnectionPtr conn);

private:
    HttpMethod stringToMethod(const std::string& method);
    std::string methodToString(HttpMethod method);
    std::string statusToString(HttpStatus status);
    
    // 路由表: method -> path -> handler
    std::unordered_map<HttpMethod, std::unordered_map<std::string, RouteHandler>> routes_;
};

/**
 * URL 解码
 */
std::string urlDecode(const std::string& str);

/**
 * JSON 简易构建器
 */
class JsonBuilder {
public:
    JsonBuilder& add(const std::string& key, const std::string& value);
    JsonBuilder& add(const std::string& key, int64_t value);
    JsonBuilder& add(const std::string& key, double value);
    JsonBuilder& add(const std::string& key, bool value);
    JsonBuilder& addObject(const std::string& key, const std::string& json);
    JsonBuilder& addArray(const std::string& key, const std::string& json);
    
    std::string build() const;

private:
    std::vector<std::pair<std::string, std::string>> items_;
};

} // namespace hcs

#endif // HTTP_HANDLER_H

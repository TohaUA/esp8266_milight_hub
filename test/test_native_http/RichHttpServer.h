#pragma once

// Test-only stand-in for RichHttpServer and the ESP8266WebServer below it. It keeps the interface
// that lib/WebServer uses, and these rules of RichHttpServer 3.1:
//   - the first registered handler that matches the method and the path wins
//   - a handler that sets neither a raw body nor any JSON sends nothing
//   - a body that is not valid JSON sets status 400, and the handler still runs
// There is no socket. A test calls request() and gets the response back.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <FS.h>
#include <TokenIterator.h>
#include <UrlTokenBindings.h>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#define CONTENT_LENGTH_UNKNOWN ((size_t) -1)

enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_HEAD, HTTP_POST, HTTP_PUT, HTTP_PATCH, HTTP_DELETE, HTTP_OPTIONS };
enum HTTPUploadStatus { UPLOAD_FILE_START, UPLOAD_FILE_WRITE, UPLOAD_FILE_END, UPLOAD_FILE_ABORTED };

struct HTTPUpload {
  HTTPUploadStatus status;
  String filename;
  size_t totalSize;
  size_t currentSize;
  uint8_t buf[2048];
};

struct FakeResponse {
  int code = 0; // 0 means that nothing was sent
  std::map<std::string, std::string> headers;
  std::string type;
  std::string body;
};

class WiFiClient : public Print {
public:
  explicit WiFiClient(FakeResponse& response) : response(response) {}

  size_t write(uint8_t c) override {
    response.body += static_cast<char>(c);
    return 1;
  }
  using Print::write;
  size_t write_P(const char* data, size_t size) { return write(data, size); }
  bool connected() const { return true; }
  uint16_t remotePort() const { return 50000; }
  void stop() {}

private:
  FakeResponse& response;
};

class AuthProvider {};

template <class T>
class PassthroughAuthProvider : public AuthProvider {
public:
  explicit PassthroughAuthProvider(const T&) {}
};

namespace RichHttp {

class Response {
public:
  explicit Response(JsonDocument& json) : json(json) {}
  void setCode(int code) { this->code = code; }
  int getCode() const { return code; }

  JsonDocument& json;

private:
  int code = 200;
};

} // namespace RichHttp

class FakeWebServer {
public:
  void begin() {}
  void handleClient() {}
  void on(const char*, HTTPMethod, std::function<void()>) {}

  WiFiClient client() { return WiFiClient(response); }
  HTTPUpload& upload() { return currentUpload; }
  bool hasArg(const char* name) const { return args.count(name) > 0; }
  String arg(const char* name) const { return hasArg(name) ? args.at(name).c_str() : ""; }

  void setContentLength(size_t) {}
  void sendHeader(const char* name, const char* value) { response.headers[name] = value; }
  void send(int code, const char* type, const String& body = "") {
    response.code = code;
    response.type = type;
    response.body += body.c_str();
  }
  void send_P(int code, const char* type, const char* body) { send(code, type, body); }
  void sendContent(const char* body) { response.body += body; }
  size_t streamFile(File& file, const char* type) {
    send(200, type, "");
    const size_t size = file.size();
    while (file.available()) {
      response.body += static_cast<char>(file.read());
    }
    return size;
  }

protected:
  FakeResponse response;
  HTTPUpload currentUpload;
  std::map<std::string, std::string> args;
};

struct FakeRequestContext {
  RichHttp::Response& response;
  const UrlTokenBindings& pathVariables;
  FakeWebServer& server;

  JsonDocument& getJsonBody() {
    if (!body) {
      body = std::make_shared<JsonDocument>();
      auto error = deserializeJson(*body, server.arg("plain").c_str());
      if (error) {
        response.json["error"]["message"] = "Error parsing JSON";
        response.setCode(400);
      }
    }
    return *body;
  }

  std::shared_ptr<JsonDocument> body;
};

namespace RichHttp { namespace Generics { namespace Configs {
struct EspressifBuiltin {
  using RequestContextType = FakeRequestContext;

  // The real ones write the firmware and restart the device. Tests can replace these.
  static inline std::function<void(FakeRequestContext&)> OtaHandlerFn = [](FakeRequestContext&) {};
  static inline std::function<void(FakeRequestContext&)> OtaSuccessHandlerFn = [](FakeRequestContext&) {};
};
}}} // namespace RichHttp::Generics::Configs

template <class Config>
class RichHttpServer : public FakeWebServer {
public:
  using Handler = std::function<void(FakeRequestContext&)>;

  class HandlerBuilder {
  public:
    HandlerBuilder(RichHttpServer& server, const char* path) : server(server), path(path) {}

    HandlerBuilder& onSimple(HTTPMethod method, std::function<void(const UrlTokenBindings*)> fn) {
      server.routes.push_back({method, path, [fn](FakeRequestContext& c) { fn(&c.pathVariables); }, nullptr});
      return *this;
    }
    HandlerBuilder& on(HTTPMethod method, Handler fn, Handler uploadFn = nullptr) {
      server.routes.push_back({method, path, fn, uploadFn});
      return *this;
    }

  private:
    RichHttpServer& server;
    std::string path;
  };

  RichHttpServer(int, const AuthProvider&) {}

  HandlerBuilder buildHandler(const char* path) { return HandlerBuilder(*this, path); }
  void clearBuilders() {}

  // file is the content of an uploaded file, for handlers that take one
  FakeResponse request(HTTPMethod method, const char* path, const std::string& body = "", const std::string& file = "") {
    response = FakeResponse();
    args.clear();
    args["plain"] = body;

    for (Route& route : routes) {
      if ((route.method != HTTP_ANY && route.method != method) || !matches(route.path, path)) {
        continue;
      }

      auto pattern = std::make_shared<TokenIterator>(route.path.c_str(), route.path.length(), '/');
      UrlTokenBindings bindings(pattern, path);

      if (route.uploadFn) {
        receiveFile(route, bindings, file);
      }
      run(route.fn, bindings);
      return response;
    }

    response.code = 404;
    response.body = "no handler";
    return response;
  }

private:
  struct Route {
    HTTPMethod method;
    std::string path;
    Handler fn;
    Handler uploadFn;
  };
  std::vector<Route> routes;

  static bool matches(const std::string& pattern, const std::string& path) {
    TokenIterator patternTokens(pattern.c_str(), pattern.length(), '/');
    TokenIterator pathTokens(path.c_str(), path.length(), '/');

    while (patternTokens.hasNext() && pathTokens.hasNext()) {
      const char* patternToken = patternTokens.nextToken();
      const char* pathToken = pathTokens.nextToken();

      if (patternToken[0] != ':' && strcmp(patternToken, pathToken) != 0) {
        return false;
      }
      if (patternTokens.hasNext() != pathTokens.hasNext()) {
        return false;
      }
    }
    return true;
  }

  void run(Handler& fn, const UrlTokenBindings& bindings) {
    JsonDocument json;
    RichHttp::Response result(json);
    FakeRequestContext context{result, bindings, *this};
    fn(context);

    if (!json.isNull()) {
      send(result.getCode(), "application/json");
      WiFiClient out = client();
      serializeJson(json, out);
    }
  }

  void receiveFile(Route& route, const UrlTokenBindings& bindings, const std::string& file) {
    currentUpload.status = UPLOAD_FILE_START;
    currentUpload.totalSize = 0;
    currentUpload.currentSize = 0;
    run(route.uploadFn, bindings);

    while (currentUpload.totalSize < file.length()) {
      currentUpload.status = UPLOAD_FILE_WRITE;
      currentUpload.currentSize = std::min(sizeof(currentUpload.buf), file.length() - currentUpload.totalSize);
      memcpy(currentUpload.buf, file.data() + currentUpload.totalSize, currentUpload.currentSize);
      run(route.uploadFn, bindings);
      currentUpload.totalSize += currentUpload.currentSize;
    }

    currentUpload.status = UPLOAD_FILE_END;
    run(route.uploadFn, bindings);
  }
};

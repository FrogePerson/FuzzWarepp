#pragma once

#include <drogon/HttpClient.h>
#include <drogon/utils/Utilities.h>
#include <json/json.h>
#include <functional>
#include <string>

class AIService {
public:
    using RawCallback = std::function<void(bool ok, const std::string& responseText, const std::string& error)>;
    using JsonCallback = std::function<void(bool ok, const Json::Value& data, const std::string& error)>;

    AIService() = default;
    ~AIService() = default;

    static const std::string API_KEY;

    static void GetInventoryFromPdf(const std::string& pdfUrl, JsonCallback callback);

private:
    static void sendToAI(drogon::HttpRequestPtr& req, RawCallback callback);
};
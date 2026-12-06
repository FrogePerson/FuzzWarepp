#include "Services/AIService.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

    Json::Value buildResponseSchema() {
        Json::Value schema(Json::objectValue);
        schema["type"] = "OBJECT";

        schema["properties"]["board_name"]["type"] = "STRING";
        schema["properties"]["board_name"]["description"] = "Board name or revision, max 5 words";

        Json::Value mcu(Json::objectValue);
        mcu["type"] = "OBJECT";
        mcu["properties"]["model"]["type"] = "STRING";
        mcu["properties"]["model"]["description"] = "Exact MCU part number, e.g. 1986BE92FI";
        mcu["properties"]["vendor"]["type"] = "STRING";
        mcu["properties"]["vendor"]["description"] = "Short manufacturer name only, 1-2 words, e.g. Milandr";
        mcu["properties"]["core_hint"]["type"] = "STRING";
        mcu["properties"]["core_hint"]["description"] = "CPU core architecture, e.g. ARM Cortex-M3";
        mcu["required"].append("model");
        mcu["required"].append("vendor");
        mcu["required"].append("core_hint");
        schema["properties"]["mcu"] = mcu;

        Json::Value devItem(Json::objectValue);
        devItem["type"] = "OBJECT";
        devItem["properties"]["name"]["type"] = "STRING";
        devItem["properties"]["name"]["description"] = "Chip part number or peripheral name";
        devItem["properties"]["type"]["type"] = "STRING";
        devItem["properties"]["type"]["enum"].append("internal_peripheral");
        devItem["properties"]["type"]["enum"].append("external_chip");
        devItem["properties"]["interface"]["type"] = "STRING";
        devItem["properties"]["interface"]["description"] = "Bus or interface name, e.g. UART, SPI, USB, GPIO";
        devItem["properties"]["pins"]["type"] = "ARRAY";
        devItem["properties"]["pins"]["items"]["type"] = "STRING";
        devItem["properties"]["purpose"]["type"] = "STRING";
        devItem["properties"]["purpose"]["description"] = "Concise 1-sentence description in Russian";
        devItem["properties"]["datasheet_needed"]["type"] = "BOOLEAN";
        devItem["required"].append("name");
        devItem["required"].append("type");
        devItem["required"].append("purpose");
        devItem["required"].append("datasheet_needed");

        schema["properties"]["devices"]["type"] = "ARRAY";
        schema["properties"]["devices"]["items"] = devItem;

        schema["required"].append("board_name");
        schema["required"].append("mcu");
        schema["required"].append("devices");
        return schema;
    }

}  // namespace

const std::string AIService::API_KEY = []() {
    const char* env = std::getenv("GEMINI_API_KEY");
    return env ? std::string(env) : std::string();
    }();

void AIService::sendToAI(drogon::HttpRequestPtr& req, RawCallback callback) {
    if (API_KEY.empty()) {
        callback(false, "", "Environment variable GEMINI_API_KEY is not set");
        return;
    }

    const char* modelEnv = std::getenv("GEMINI_MODEL");
    const std::string model = (modelEnv && *modelEnv) ? modelEnv : "gemini-3.5-flash";

    const char* baseEnv = std::getenv("GEMINI_API_BASE");
    const std::string apiBase = (baseEnv && *baseEnv) ? baseEnv : "https://generativelanguage.googleapis.com";

    const std::string targetPath = "/v1beta/models/" + model + ":generateContent";
    req->setPathEncode(false);
    req->setPath(targetPath);
    req->setMethod(drogon::Post);
    req->addHeader("x-goog-api-key", API_KEY);
    req->addHeader("Connection", "close");

    std::cout << "[AIService] POST " << apiBase << targetPath << std::endl;

    auto client = drogon::HttpClient::newHttpClient(apiBase);
    client->sendRequest(
        req,
        [client, callback = std::move(callback)](
            drogon::ReqResult result,
            const drogon::HttpResponsePtr& resp) {
                if (result != drogon::ReqResult::Ok || !resp) {
                    callback(false, "", "Network error calling Gemini API");
                    return;
                }

                if (resp->getStatusCode() != drogon::k200OK) {
                    callback(false, "",
                        "Gemini API returned HTTP " +
                        std::to_string(static_cast<int>(resp->getStatusCode())) +
                        ": " + std::string(resp->getBody()));
                    return;
                }

                auto geminiJson = resp->getJsonObject();
                if (!geminiJson) {
                    callback(false, "", "Invalid JSON in Gemini API response");
                    return;
                }

                if (geminiJson->isMember("candidates")) {
                    const auto& candidates = (*geminiJson)["candidates"];
                    if (!candidates.isArray() || candidates.empty()) {
                        callback(false, "", "Empty candidates array in Gemini response");
                        return;
                    }
                    const auto& parts = candidates[0]["content"]["parts"];
                    if (!parts.isArray() || parts.empty() || !parts[0].isMember("text")) {
                        callback(false, "", "Missing text block in Gemini response");
                        return;
                    }
                    callback(true, parts[0]["text"].asString(), "");
                    return;
                }

                callback(true, std::string(resp->getBody()), "");
        },
        180.0
    );
}

void AIService::GetInventoryFromPdf(const std::string& pdfUrl, JsonCallback callback) {
    if (!fs::exists(pdfUrl) || !fs::is_regular_file(pdfUrl)) {
        callback(false, Json::Value(), "File not found: " + pdfUrl);
        return;
    }

    std::ifstream in(pdfUrl, std::ios::binary);
    if (!in) {
        callback(false, Json::Value(), "Failed to open file: " + pdfUrl);
        return;
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string pdfBytes = buffer.str();

    const std::string pdfBase64 = drogon::utils::base64Encode(
        reinterpret_cast<const unsigned char*>(pdfBytes.data()),
        pdfBytes.size());

    Json::Value pdfPart(Json::objectValue);
    pdfPart["inline_data"]["mime_type"] = "application/pdf";
    pdfPart["inline_data"]["data"] = pdfBase64;

    Json::Value textPart(Json::objectValue);
    textPart["text"] =
        "Analyze the technical documentation, tables, and electrical schematics in this PDF. "
        "Identify the target microcontroller (mcu) and compile a list of all peripherals and external chips (devices): "
        "active internal MCU peripherals (type = internal_peripheral: UART, GPIO, timers, Flash, etc.) "
        "and external chips/components on the board (type = external_chip), including those labeled only on schematics. "
        "Do NOT include the main MCU itself inside the devices array. "
        "Keep every string field strictly concise: vendor must be only the company name (1-2 words), never repeat text. "
        "For each device specify interface, connected pins, whether a separate datasheet is needed "
        "(true if firmware talks to it over a bus/protocol; false for power/LEDs), "
        "and write the purpose field concisely in Russian.";

    Json::Value content(Json::objectValue);
    content["parts"].append(pdfPart);
    content["parts"].append(textPart);

    Json::Value payload(Json::objectValue);
    payload["contents"].append(content);
    payload["generationConfig"]["temperature"] = 0.1;
    payload["generationConfig"]["maxOutputTokens"] = 4096;
    payload["generationConfig"]["responseMimeType"] = "application/json";
    payload["generationConfig"]["responseSchema"] = buildResponseSchema();

    auto req = drogon::HttpRequest::newHttpJsonRequest(payload);

    std::cout << "[AIService] Sending PDF (" << pdfBytes.size() << " bytes) for analysis..." << std::endl;

    sendToAI(req, [callback = std::move(callback)](
        bool ok,
        const std::string& rawText,
        const std::string& error) {
            if (!ok) {
                callback(false, Json::Value(), error);
                return;
            }

            Json::Value inventory;
            Json::CharReaderBuilder readerBuilder;
            std::string parseErr;
            std::istringstream iss(rawText);
            if (!Json::parseFromStream(readerBuilder, iss, &inventory, &parseErr)) {
                callback(false, Json::Value(), "Failed to parse JSON from Gemini: " + parseErr);
                return;
            }

            callback(true, inventory, "");
        });
}
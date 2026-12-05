#include "treemk/ai.hpp"

#include <cctype>

#include "nlohmann/json.hpp"

using nlohmann::json;

namespace treemk::core::ai {

namespace {
const char* kPersona = "You are a helpful writing assistant.";
const char* kContract =
    "Respond with the modified "
    "or generated text in markdown format. Place the main result text "
    "inside a code block delimited by triple backticks (```) with "
    "'result' as the language identifier. Example format:\n"
    "```result\n"
    "your modified text here\n"
    "```\n"
    "You may include brief explanations outside the code block if "
    "helpful, but the edited text must be inside the ```result code "
    "block.";
}  // namespace

std::string systemPrompt() {
    return std::string(kPersona) + " " + kContract;
}

std::string systemPrompt(const std::string& custom) {
    if (custom.empty()) {
        return systemPrompt();
    }
    if (custom.find("```result") != std::string::npos) {
        return custom;  // caller knows the contract; use verbatim
    }
    return custom + "\n\n" + kContract;
}

std::string userPrompt(const std::string& instruction,
                       const std::string& content) {
    if (content.empty()) {
        return instruction;
    }
    return instruction + "\n\nContent:\n" + content;
}

Request ollamaRequest(const ProviderConfig& cfg, const std::string& user) {
    json body;
    body["model"] = cfg.model;
    body["stream"] = false;
    body["prompt"] = user;
    Request r;
    r.url = cfg.endpoint + "/api/generate";
    r.jsonBody = body.dump();
    return r;
}

Request openaiRequest(const ProviderConfig& cfg, const std::string& system,
                      const std::string& user) {
    json body;
    body["model"] = cfg.model;
    body["messages"] = {{{"role", "system"}, {"content", system}},
                        {{"role", "user"}, {"content", user}}};
    Request r;
    r.url = cfg.endpoint + "/chat/completions";
    r.jsonBody = body.dump();
    r.bearerToken = cfg.apiKey;
    return r;
}

std::string parseOllamaResponse(const std::string& text, std::string* error) {
    json j = json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (j.is_discarded()) {
        if (error) *error = "invalid JSON in provider response";
        return {};
    }
    if (j.contains("error")) {
        const json& e = j["error"];
        if (error) {
            *error = e.is_string() ? e.get<std::string>()
                                   : e.dump();
        }
        return {};
    }
    if (j.contains("response") && j["response"].is_string()) {
        return j["response"].get<std::string>();
    }
    if (error) *error = "no response field";
    return {};
}

std::string parseOpenaiResponse(const std::string& text, std::string* error) {
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded()) {
        if (error) *error = "invalid JSON in provider response";
        return {};
    }
    if (j.contains("error")) {
        const json& e = j["error"];
        if (error) {
            *error =
                e.is_object() && e.contains("message") && e["message"].is_string()
                    ? e["message"].get<std::string>()
                    : e.dump();
        }
        return {};
    }
    if (j.contains("choices") && j["choices"].is_array() &&
        !j["choices"].empty()) {
        const json& c0 = j["choices"][0];
        if (c0.contains("message") && c0["message"].contains("content") &&
            c0["message"]["content"].is_string()) {
            return c0["message"]["content"].get<std::string>();
        }
    }
    if (error) *error = "no choices in response";
    return {};
}

std::string extractResult(const std::string& response) {
    // First ```result ... ``` fenced block (non-greedy, specs/ai.md §4).
    std::size_t pos = 0;
    while ((pos = response.find("```", pos)) != std::string::npos) {
        std::size_t lineEnd = response.find('\n', pos);
        if (lineEnd == std::string::npos) {
            break;
        }
        std::string info = response.substr(pos + 3, lineEnd - (pos + 3));
        // trim
        std::size_t b = info.find_first_not_of(" \t\r");
        std::size_t e = info.find_last_not_of(" \t\r");
        if (b != std::string::npos) {
            info = info.substr(b, e - b + 1);
        }
        if (info == "result") {
            std::size_t close = response.find("```", lineEnd + 1);
            if (close != std::string::npos) {
                std::string inner =
                    response.substr(lineEnd + 1, close - (lineEnd + 1));
                // trim trailing newline(s)
                while (!inner.empty() &&
                       (inner.back() == '\n' || inner.back() == '\r')) {
                    inner.pop_back();
                }
                return inner;
            }
            break;  // unterminated
        }
        pos = lineEnd + 1;
    }
    return response;
}

}  // namespace treemk::core::ai

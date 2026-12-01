#pragma once

#include <string>

// AI provider request/response logic per docs/specs/ai.md. Toolkit-free and
// JSON-only so it is unit-testable with recorded fixtures (D5/D6); the actual
// HTTP send happens in net/HttpClient.

namespace treemk::core::ai {

struct ProviderConfig {
    std::string endpoint;  // e.g. http://localhost:11434 or .../v1
    std::string model;
    std::string apiKey;  // openai only
    int timeoutSec = 60;
};

struct Request {
    std::string url;
    std::string jsonBody;
    std::string bearerToken;  // "" = no Authorization header
};

// Fixed v1 system prompt (specs/ai.md §3); editable prompts land in S7.
std::string systemPrompt();

// instruction + optional document content (specs/ai.md §5).
std::string userPrompt(const std::string& instruction,
                       const std::string& content);

Request ollamaRequest(const ProviderConfig& cfg, const std::string& user);
Request openaiRequest(const ProviderConfig& cfg, const std::string& system,
                      const std::string& user);

// Response parsing (specs/ai.md §2). On failure return empty + set *error.
std::string parseOllamaResponse(const std::string& json, std::string* error);
std::string parseOpenaiResponse(const std::string& json, std::string* error);

// Extract the ```result ... ``` block (specs/ai.md §4); else whole response.
std::string extractResult(const std::string& response);

}  // namespace treemk::core::ai

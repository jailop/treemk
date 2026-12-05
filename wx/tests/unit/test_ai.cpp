#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "treemk/ai.hpp"

using namespace treemk::core::ai;

TEST_CASE("ai: ollama request payload (specs/ai.md §2)") {
    ProviderConfig cfg;
    cfg.endpoint = "http://localhost:11434";
    cfg.model = "llama3.2";
    Request r = ollamaRequest(cfg, "fix this\n\nContent:\nhello");
    CHECK(r.url == "http://localhost:11434/api/generate");
    CHECK(r.bearerToken.empty());
    // JSON contract without a parser: exact substrings must exist.
    CHECK(r.jsonBody.find("\"model\":\"llama3.2\"") != std::string::npos);
    CHECK(r.jsonBody.find("\"stream\":false") != std::string::npos);
    CHECK(r.jsonBody.find("fix this") != std::string::npos);
}

TEST_CASE("ai: openai request payload + bearer") {
    ProviderConfig cfg;
    cfg.endpoint = "https://api.openai.com/v1";
    cfg.model = "gpt-4o-mini";
    cfg.apiKey = "sk-test";
    Request r = openaiRequest(cfg, "SYS", "USR");
    CHECK(r.url == "https://api.openai.com/v1/chat/completions");
    CHECK(r.bearerToken == "sk-test");
    CHECK(r.jsonBody.find("\"role\":\"system\"") != std::string::npos);
    CHECK(r.jsonBody.find("SYS") != std::string::npos);
    CHECK(r.jsonBody.find("USR") != std::string::npos);
}

TEST_CASE("ai: ollama response parse — recorded fixtures") {
    std::string err;
    CHECK(parseOllamaResponse(R"({"response":"Hello **world**","done":true})",
                              &err) == "Hello **world**");
    CHECK(err.empty());
    CHECK(parseOllamaResponse(R"({"error":"model not found"})", &err).empty());
    CHECK(err == "model not found");
    CHECK(parseOllamaResponse("not json", &err).empty());
    CHECK(!err.empty());
}

TEST_CASE("ai: openai response parse — recorded fixtures") {
    std::string err;
    const char* ok =
        R"({"choices":[{"message":{"role":"assistant","content":"Result text"}}]})";
    CHECK(parseOpenaiResponse(ok, &err) == "Result text");
    CHECK(parseOpenaiResponse(
              R"({"error":{"message":"Invalid API key"}})", &err).empty());
    CHECK(err == "Invalid API key");
    CHECK(parseOpenaiResponse(R"({"choices":[]})", &err).empty());
}

TEST_CASE("ai: extractResult (specs/ai.md §4)") {
    std::string resp =
        "Here is the edit:\n```result\nfixed **text**\nmore\n```\nDone.";
    CHECK(extractResult(resp) == "fixed **text**\nmore");
    // plain ``` block (no 'result' info) -> whole response
    std::string other = "note\n```\ncode\n```\nend";
    CHECK(extractResult(other) == other);
    // no fence at all
    CHECK(extractResult("just text") == "just text");
    // unterminated result block -> whole response (reference parity)
    std::string open = "x ```result\nabc";
    CHECK(extractResult(open) == open);
    // second result block used when first is non-result fence
    std::string two = "```\nsnippet\n```\nthen ```result\nREAL\n```";
    CHECK(extractResult(two) == "REAL");
}

TEST_CASE("ai: user prompt assembly (§5)") {
    CHECK(userPrompt("do X", "").empty() == false);
    CHECK(userPrompt("do X", "") == "do X");
    CHECK(userPrompt("do X", "doc") == "do X\n\nContent:\ndoc");
}

TEST_CASE("ai: system prompt contains result-block contract (§3)") {
    const std::string p = systemPrompt();
    CHECK(p.find("```result") != std::string::npos);
    CHECK(p.find("markdown") != std::string::npos);
}

TEST_CASE("ai: custom system prompt keeps result-block contract") {
    CHECK(systemPrompt(std::string()) == systemPrompt());
    const std::string c = systemPrompt("You are a terse poet.");
    CHECK(c.find("You are a terse poet.") != std::string::npos);
    CHECK(c.find("```result") != std::string::npos);  // contract appended
    // Caller already including the contract: verbatim.
    const std::string v = systemPrompt("Say hi in ```result blocks.");
    CHECK(v == "Say hi in ```result blocks.");
}

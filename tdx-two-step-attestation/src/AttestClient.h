#pragma once

#include <fstream>
#include <iostream>
#include <unordered_map>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "HttpClient_I.h"
#include "Utils.h"
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace AttestClient {
  /**
   * @brief Configuration structure for attestation requests
   */
  typedef struct Config {
    std::string attestation_url;    // URL of the attestation provider endpoint
    std::string attestation_type;   // "maa" or "amber"
    std::string evidence;           // Base64url encoded TDX quote
    std::string claims;             // Base64url encoded runtime data/claims
    std::string api_key;            // API key (required for Amber)
  } Config;

  /**
   * @brief Sends the TDX quote to an attestation provider for verification
   * 
   * This is STEP 2 of the two-step attestation process.
   * Step 1 is GetHardwarePlatformEvidence() which retrieves the TDX quote.
   * 
   * @param config Configuration containing attestation URL, provider type, quote, and claims
   * @param http_client HTTP client instance for making the request
   * @return JWT token string on success, throws exception on failure
   */
  inline std::string VerifyEvidence(const AttestClient::Config &config, HttpClient_I &http_client) {
    std::string url = config.attestation_url;
    std::string encoded_quote = config.evidence;
    std::string encoded_claims = config.claims;
    std::string attestation_type = config.attestation_type;

    // headers needed for requests
    std::vector<std::string> headers = {
        "Accept:application/json",
        "Content-Type:application/json"};

    // checks where we are sending the request
    std::stringstream stream;
    if (Utils::case_insensitive_compare(attestation_type, "maa")) {
      // Microsoft Azure Attestation (MAA) request format
      stream << "{\"quote\":\"" << encoded_quote
             << "\",\"runtimeData\":{\"data\":\""
             << encoded_claims << "\",\"dataType\":\"JSON\"}}";
    }
    else if (Utils::case_insensitive_compare(attestation_type, "amber")) {
      // Intel Trust Authority (Amber) request format
      std::string api_key_header = "x-api-key:" + config.api_key;
      headers.push_back(api_key_header.c_str());
      stream << "{\"quote\":\"" << Utils::base64url_to_base64(encoded_quote) << "\"";
      stream << "}";
    }
    else {
      throw std::runtime_error("Attestation type was not provided");
    }

    std::string response;
    std::string request_body = stream.str();

    std::cout << "Starting attestation request..." << std::endl;
    std::cout << "Attestation endpoint: " << url << std::endl;

    int status = http_client.InvokeHttpRequest(
        response,
        url,
        HttpClient_I::HttpVerb::POST,
        headers,
        request_body);

    if (status != 0) {
      std::stringstream stream;
      stream << "Failed to reach attestation endpoint. Error Code: " << std::to_string(status);
      throw std::runtime_error(stream.str());
    }

    if (response.empty()) {
      throw std::runtime_error("Empty reponse received from attestation endpoint");
    }

    try {
      json json_response = json::parse(response);
      return json_response["token"];
    }
    catch (const std::exception &e) {
      throw;
    }
  }
};


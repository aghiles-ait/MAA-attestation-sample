/**
 * TDX Two-Step Attestation Application
 * 
 * This application demonstrates the two-step manual attestation approach:
 *   Step 1: GetHardwarePlatformEvidence() - Retrieves TDX quote from Azure IMDS
 *   Step 2: AttestClient::VerifyEvidence() - Sends quote to attestation provider (MAA or Amber)
 * 
 * This approach allows flexibility in supporting multiple attestation providers
 * (Microsoft Azure Attestation and Intel Trust Authority/Amber).
 */

#include <iostream>
#include <stdarg.h>
#include <vector>
#include <AttestationClient.h>
#include <string>
#include <map>
#include <chrono>
#include <nlohmann/json.hpp>
#include "src/Utils.h"
#include "src/Logger.h"
#include "src/AttestClient.h"
#include "src/HttpClient.h"

using json = nlohmann::json;
using namespace std;
using namespace std::chrono;

#ifndef PLATFORM_UNIX
static char *optarg = nullptr;
static int optind = 1;
static int getopt(int argc, char *const argv[], const char *optstring) {
  if (
      (argv == nullptr) ||
      (optind >= argc) ||
      (argv[optind][0] != '-') ||
      (argv[optind][0] == 0)) {
    return -1;
  }

  int opt = argv[optind][1];
  const char *p = strchr(optstring, opt);

  if (p == NULL) {
    return '?';
  }
  if (p[1] == ':') {
    optind++;
    if (optind >= argc) {
      return '?';
    }
    optarg = argv[optind];
    optind++;
  }
  return opt;
}
#endif

void usage(char *programName) {
  printf("TDX Two-Step Attestation Application\n\n");
  printf("Usage: %s [arguments]\n", programName);
  printf("   Options:\n");
  printf("\t-c Config file (required)\n");
  printf("\t-h Print this help menu\n\n");
  printf("   Examples:\n");
  printf("\t%s -c maa_config.json    # Attest with Microsoft Azure Attestation\n", programName);
  printf("\t%s -c amber_config.json  # Attest with Intel Trust Authority\n", programName);
  printf("\t%s -h\n", programName);
}

int main(int argc, char *argv[]) {
  std::string config_filename;

  int opt;
  while ((opt = getopt(argc, argv, "c:h")) != -1) {
    switch (opt) {
    case 'c':
      config_filename.assign(optarg);
      break;
    case 'h':
      usage(argv[0]);
      exit(0);
    case ':':
      fprintf(stderr, "Option needs a value\n");
      exit(1);
    default:
      usage(argv[0]);
      exit(1);
    }
  }

  try {
    // User must provide a config file
    if (config_filename.empty()) {
      fprintf(stderr, "Error: Config file is missing\n\n");
      usage(argv[0]);
      exit(1);
    }

    // =========================================================================
    // CONFIGURATION: Parse config file and validate settings
    // =========================================================================
    cout << "=== Configuration ===" << endl;
    cout << "Loading config file: " << config_filename << endl;

    std::ifstream config_file(config_filename);
    if (!config_file.is_open()) {
      fprintf(stderr, "Error: Could not open config file: %s\n", config_filename.c_str());
      exit(1);
    }
    json config = json::parse(config_file);
    config_file.close();

    // Required: attestation_url
    std::string attestation_url;
    if (!config.contains("attestation_url")) {
      fprintf(stderr, "Error: 'attestation_url' is missing from config\n\n");
      usage(argv[0]);
      exit(1);
    }
    attestation_url = config["attestation_url"];

    // Required: attestation_provider (maa or amber)
    std::string provider;
    if (!config.contains("attestation_provider")) {
      fprintf(stderr, "Error: 'attestation_provider' is missing from config\n\n");
      usage(argv[0]);
      exit(1);
    }
    provider = config["attestation_provider"];

    if (!Utils::case_insensitive_compare(provider, "amber") &&
        !Utils::case_insensitive_compare(provider, "maa")) {
      fprintf(stderr, "Error: 'attestation_provider' must be 'maa' or 'amber'\n\n");
      usage(argv[0]);
      exit(1);
    }

    // Optional: api_key (required for Amber)
    std::string api_key;
    if (config.contains("api_key")) {
      api_key = config["api_key"];
    }

    // Amber requires an API key
    if (api_key.empty() && Utils::case_insensitive_compare(provider, "amber")) {
      fprintf(stderr, "Error: 'api_key' is required for Amber attestation provider\n\n");
      usage(argv[0]);
      exit(1);
    }

    // Optional: enable_metrics
    bool metrics_enabled = false;
    if (config.contains("enable_metrics")) {
      metrics_enabled = config["enable_metrics"];
    }

    // Optional: output_filename (to save raw TDX quote)
    std::string output_filename;
    if (config.contains("output_filename")) {
      output_filename = config["output_filename"];
    }

    // Optional: claims (user-defined claims to include in attestation)
    std::string client_payload;
    json user_claims = config["claims"];
    if (!user_claims.is_null()) {
      client_payload = user_claims.dump();
    }

    cout << "Attestation Provider: " << provider << endl;
    cout << "Attestation URL: " << attestation_url << endl;
    cout << endl;

    // =========================================================================
    // STEP 1: Get Hardware Platform Evidence (TDX Quote from IMDS)
    // =========================================================================
    cout << "=== STEP 1: Get Hardware Platform Evidence ===" << endl;

    AttestationClient *attestation_client = nullptr;
    Logger *log_handle = new Logger();

    // Initialize the attestation client library
    if (!Initialize(log_handle, &attestation_client)) {
      fprintf(stderr, "Error: Failed to initialize attestation client\n");
      Uninitialize();
      exit(1);
    }

    attest::AttestationResult result;
    unsigned char *evidence = nullptr;

    cout << "Requesting TDX quote from Azure IMDS..." << endl;

    auto quote_start = high_resolution_clock::now();

    // THIS IS STEP 1: Retrieve the TDX quote from the hardware
    result = attestation_client->GetHardwarePlatformEvidence(&evidence);

    auto quote_stop = high_resolution_clock::now();
    duration<double, std::milli> quote_elapsed = quote_stop - quote_start;

    if (result.code_ != attest::AttestationResult::ErrorCode::SUCCESS) {
      fprintf(stderr, "Error: Failed to get hardware platform evidence\n");
      fprintf(stderr, "Error code: %d\n", static_cast<int>(result.code_));
      if (!result.description_.empty()) {
        fprintf(stderr, "Description: %s\n", result.description_.c_str());
      }
      Uninitialize();
      exit(1);
    }

    std::string quote_data = reinterpret_cast<char *>(evidence);
    cout << "Successfully retrieved TDX quote from IMDS" << endl;
    cout << "Time taken: " << quote_elapsed.count() << " ms" << endl;
    cout << endl;

    // Parse the JSON response from IMDS
    json json_response = json::parse(quote_data);

    // Display the full IMDS response
    cout << "=== IMDS Response ===" << endl;
    cout << json_response.dump(4) << endl;
    cout << endl;

    // Extract the base64url-encoded quote
    std::string encoded_quote = json_response["quote"];
    if (encoded_quote.empty()) {
      fprintf(stderr, "Error: Empty quote received from IMDS\n");
      Uninitialize();
      exit(1);
    }

    // Decode quote to raw bytes (for optional saving)
    std::vector<unsigned char> quote_bytes = Utils::base64url_to_binary(encoded_quote);
    cout << "Quote size: " << quote_bytes.size() << " bytes" << endl;

    // Optionally save the raw TDX quote to a file
    if (!output_filename.empty()) {
      std::ofstream output_file(output_filename, std::ios::out | std::ios::binary);
      output_file.write((char *)quote_bytes.data(), quote_bytes.size());
      output_file.close();
      cout << "Raw quote saved to: " << output_filename << endl;
    }

    // Extract runtime data/claims from IMDS response
    std::string encoded_claims = json_response["runtimeData"]["data"];
    cout << endl;

    // =========================================================================
    // STEP 2: Verify Evidence with Attestation Provider
    // =========================================================================
    cout << "=== STEP 2: Verify Evidence with " << provider << " ===" << endl;

    HttpClient http_client;
    AttestClient::Config attestation_config = {
        attestation_url,
        provider,
        encoded_quote,
        encoded_claims,
        api_key
    };

    auto attest_start = high_resolution_clock::now();

    // THIS IS STEP 2: Send the quote to the attestation provider for verification
    std::string jwt_token = AttestClient::VerifyEvidence(attestation_config, http_client);

    auto attest_stop = high_resolution_clock::now();
    duration<double, std::milli> attest_elapsed = attest_stop - attest_start;

    if (jwt_token.empty()) {
      fprintf(stderr, "Error: Empty JWT token received from attestation provider\n");
      Uninitialize();
      exit(1);
    }

    // =========================================================================
    // SUCCESS: Display Results
    // =========================================================================
    cout << endl;
    cout << "============================================" << endl;
    cout << "  Hardware Attestation PASSED Successfully!" << endl;
    cout << "============================================" << endl;
    cout << endl;

    cout << "=== JWT Token ===" << endl;
    cout << jwt_token << endl;
    cout << endl;

    // Display timing metrics if enabled
    if (metrics_enabled) {
      cout << "=== Performance Metrics ===" << endl;
      cout << "  Evidence Request (Step 1): " << quote_elapsed.count() << " ms" << endl;
      cout << "  Attestation Request (Step 2): " << attest_elapsed.count() << " ms" << endl;
      cout << "  Total Time: " << (quote_elapsed.count() + attest_elapsed.count()) << " ms" << endl;
      cout << endl;

      // Save metrics to JSON file
      json metrics;
      metrics["evidence_request_ms"] = quote_elapsed.count();
      metrics["attestation_request_ms"] = attest_elapsed.count();
      metrics["total_ms"] = quote_elapsed.count() + attest_elapsed.count();
      metrics["provider"] = provider;

      std::ofstream metrics_file("metrics.json");
      if (metrics_file.is_open()) {
        metrics_file << metrics.dump(4);
        metrics_file.close();
        cout << "Metrics saved to: metrics.json" << endl;
      }
    }

    // Cleanup - Uninitialize() handles internal cleanup
    // Note: Don't delete log_handle as it may be managed by the library
    Uninitialize();

    return 0;
  }
  catch (std::exception &e) {
    cerr << "Exception occurred: " << e.what() << endl;
    Uninitialize();
    exit(1);
  }
}


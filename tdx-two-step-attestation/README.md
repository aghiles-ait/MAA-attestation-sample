# TDX Two-Step Attestation Application

This application demonstrates the **two-step manual attestation approach** for Intel TDX (Trust Domain Extensions) virtual machines running on Azure.

## Overview

Unlike the single-call `Attest()` API, this approach separates attestation into two distinct steps:

| Step | API Call | Description |
|------|----------|-------------|
| **Step 1** | `GetHardwarePlatformEvidence()` | Retrieves the TDX quote from Azure IMDS |
| **Step 2** | `AttestClient::VerifyEvidence()` | Sends the quote to an attestation provider for verification |

This approach provides flexibility to support **multiple attestation providers**:
- **MAA** - Microsoft Azure Attestation
- **Amber** - Intel Trust Authority

## Prerequisites

- Azure TDX Confidential VM
- Azure Guest Attestation library (`azguestattestation`)
- libcurl
- nlohmann-json
- jsoncpp
- Boost libraries

### Install Dependencies (Ubuntu)

Use the provided installation script in the `installation/` folder at the project root:

```bash
cd ../installation
./install.sh
```

This will install all required dependencies including:
- Build tools (cmake, build-essential)
- Libraries (libcurl, libjsoncpp, libboost, nlohmann-json)
- libssl1.1 (required for azguestattestation on newer Ubuntu)
- Azure Guest Attestation package (from `../installation/package/`)

## Building

```bash
cd tdx-two-step-attestation
mkdir build && cd build
cmake ..
make
```

## Usage

```bash
# Attest with Microsoft Azure Attestation (MAA)
./TdxTwoStepAttest -c ../maa_config.json

# Attest with Intel Trust Authority (Amber)
./TdxTwoStepAttest -c ../amber_config.json

# Show help
./TdxTwoStepAttest -h
```

## Configuration Files

### MAA Configuration (`maa_config.json`)

```json
{
  "attestation_url": "https://sharedeus2e.eus2e.attest.azure.net/attest/TdxVm?api-version=2023-04-01-preview",
  "attestation_provider": "maa",
  "enable_metrics": true,
  "output_filename": "tdx_quote.bin"
}
```

### Amber/Intel Trust Authority Configuration (`amber_config.json`)

```json
{
  "attestation_url": "https://api.trustauthority.intel.com/appraisal/v1/attest",
  "attestation_provider": "amber",
  "api_key": "YOUR_API_KEY_HERE",
  "enable_metrics": true
}
```

### Configuration Options

| Field | Required | Description |
|-------|----------|-------------|
| `attestation_url` | Yes | URL of the attestation service endpoint |
| `attestation_provider` | Yes | `"maa"` or `"amber"` |
| `api_key` | For Amber | Intel Trust Authority API key |
| `enable_metrics` | No | Enable timing metrics (default: false) |
| `output_filename` | No | Save raw TDX quote to file |
| `claims` | No | Custom claims to include in attestation |

## How It Works

### Step 1: Get Hardware Platform Evidence

```cpp
// Initialize the attestation client
AttestationClient *attestation_client = nullptr;
Initialize(log_handle, &attestation_client);

// Retrieve TDX quote from Azure IMDS
unsigned char *evidence = nullptr;
result = attestation_client->GetHardwarePlatformEvidence(&evidence);
```

The `GetHardwarePlatformEvidence()` call contacts the Azure Instance Metadata Service (IMDS) to retrieve a TDX quote signed by the hardware.

### Step 2: Verify Evidence

```cpp
AttestClient::Config config = {
    attestation_url,
    provider,        // "maa" or "amber"
    encoded_quote,
    encoded_claims,
    api_key
};

std::string jwt_token = AttestClient::VerifyEvidence(config, http_client);
```

The `VerifyEvidence()` function sends the quote to the configured attestation provider, which validates:
- The TDX quote signature
- The measurement registers (MRTD, RTMR)
- Runtime data integrity

On success, a signed JWT token is returned containing claims about the TEE (Trusted Execution Environment).

## Output

On successful attestation, you'll see:
1. IMDS response with the TDX quote
2. JWT token from the attestation provider
3. Performance metrics (if enabled)

Example output:
```
=== STEP 1: Get Hardware Platform Evidence ===
Requesting TDX quote from Azure IMDS...
Successfully retrieved TDX quote from IMDS
Time taken: 245.32 ms

=== STEP 2: Verify Evidence with maa ===
Starting attestation request...
Attestation endpoint: https://sharedeus2e.eus2e.attest.azure.net/...

============================================
  Hardware Attestation PASSED Successfully!
============================================

=== JWT Token ===
eyJhbGciOiJSUzI1NiIs...
```

## Project Structure

```
MAA-attestation-sample/
├── .gitignore
├── installation/
│   ├── install.sh                              # Dependency installation script
│   └── package/
│       └── azguestattestation1_1.0.3_amd64.deb # Azure Guest Attestation package
└── tdx-two-step-attestation/
    ├── CMakeLists.txt          # Build configuration
    ├── main.cpp                # Main application with two-step attestation
    ├── maa_config.json         # MAA configuration
    ├── amber_config.json       # Intel Trust Authority configuration
    ├── README.md               # This file
    └── src/
        ├── AttestClient.h      # Step 2: VerifyEvidence implementation
        ├── HttpClient.h        # HTTP client header
        ├── HttpClient.cpp      # HTTP client implementation (libcurl)
        ├── HttpClient_I.h      # HTTP client interface
        ├── Logger.h            # Logging implementation
        └── Utils.h             # Base64/utility functions
```

## License

This project is based on the Azure Confidential Computing CVM Guest Attestation samples.


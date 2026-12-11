// Copyright 2026 Arvikasoft.

#include "WorkOSAuthPKCE.h"
#include "Misc/Base64.h"
#include "Misc/SecureHash.h"
#include "HAL/PlatformMisc.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthPKCE, Log, All);

FWorkOSAuthPKCEParams UWorkOSAuthPKCE::GeneratePKCEParams()
{
	FWorkOSAuthPKCEParams Params;

	// Generate code verifier (128 characters)
	Params.CodeVerifier = GenerateCodeVerifier();

	// Generate code challenge from verifier
	Params.CodeChallenge = GenerateCodeChallenge(Params.CodeVerifier);

	// Generate state for CSRF protection (32 characters)
	Params.State = GenerateState();

	UE_LOG(LogWorkOSAuthPKCE, Log,
		TEXT("Generated PKCE params: Verifier=%s..., Challenge=%s..., State=%s..."),
		*Params.CodeVerifier.Left(20),
		*Params.CodeChallenge.Left(20),
		*Params.State.Left(20)
	);

	return Params;
}

FString UWorkOSAuthPKCE::GenerateCodeVerifier()
{
	// Generate 96 random bytes (96 bytes * 4/3 = 128 base64 characters)
	TArray<uint8> RandomBytes = GenerateRandomBytes(96);

	// Encode to base64url
	FString Verifier = EncodeBase64Url(RandomBytes);

	// Ensure exactly 128 characters
	if (Verifier.Len() > 128)
	{
		Verifier = Verifier.Left(128);
	}

	return Verifier;
}

FString UWorkOSAuthPKCE::GenerateCodeChallenge(const FString& CodeVerifier)
{
	// Compute SHA-256 hash of code verifier
	TArray<uint8> Hash = ComputeSHA256(CodeVerifier);

	// Encode hash to base64url
	return EncodeBase64Url(Hash);
}

FString UWorkOSAuthPKCE::GenerateState()
{
	// Generate 24 random bytes (24 bytes * 4/3 = 32 base64 characters)
	TArray<uint8> RandomBytes = GenerateRandomBytes(24);

	// Encode to base64url
	FString State = EncodeBase64Url(RandomBytes);

	// Ensure exactly 32 characters
	if (State.Len() > 32)
	{
		State = State.Left(32);
	}

	return State;
}

bool UWorkOSAuthPKCE::ValidatePKCEParams(const FWorkOSAuthPKCEParams& Params, FString& OutErrorMessage)
{
	// Validate code verifier
	if (Params.CodeVerifier.IsEmpty())
	{
		OutErrorMessage = TEXT("Code verifier is empty");
		return false;
	}

	if (Params.CodeVerifier.Len() < 43 || Params.CodeVerifier.Len() > 128)
	{
		OutErrorMessage = FString::Printf(
			TEXT("Code verifier length must be 43-128 characters, got %d"),
			Params.CodeVerifier.Len()
		);
		return false;
	}

	// Validate code challenge
	if (Params.CodeChallenge.IsEmpty())
	{
		OutErrorMessage = TEXT("Code challenge is empty");
		return false;
	}

	// Validate state
	if (Params.State.IsEmpty())
	{
		OutErrorMessage = TEXT("State is empty");
		return false;
	}

	if (Params.State.Len() < 32)
	{
		OutErrorMessage = FString::Printf(
			TEXT("State should be at least 32 characters, got %d"),
			Params.State.Len()
		);
		return false;
	}

	// Validate challenge method
	if (Params.CodeChallengeMethod != TEXT("S256"))
	{
		OutErrorMessage = FString::Printf(
			TEXT("Code challenge method must be 'S256', got '%s'"),
			*Params.CodeChallengeMethod
		);
		return false;
	}

	return true;
}

TArray<uint8> UWorkOSAuthPKCE::GenerateRandomBytes(int32 NumBytes)
{
	TArray<uint8> RandomBytes;
	RandomBytes.SetNumUninitialized(NumBytes);

	// Use FGuid for random bytes generation (cryptographically secure enough for PKCE)
	for (int32 i = 0; i < NumBytes; i += 16)
	{
		FGuid Guid = FGuid::NewGuid();
		const uint8* GuidBytes = reinterpret_cast<const uint8*>(&Guid);
		int32 BytesToCopy = FMath::Min(16, NumBytes - i);
		FMemory::Memcpy(&RandomBytes[i], GuidBytes, BytesToCopy);
	}

	return RandomBytes;
}

FString UWorkOSAuthPKCE::EncodeBase64Url(const TArray<uint8>& Data)
{
	// Encode to standard base64
	FString Base64 = FBase64::Encode(Data);

	// Convert to base64url (RFC 4648 �5)
	// Replace '+' with '-'
	Base64.ReplaceInline(TEXT("+"), TEXT("-"));
	// Replace '/' with '_'
	Base64.ReplaceInline(TEXT("/"), TEXT("_"));
	// Remove padding '='
	Base64.ReplaceInline(TEXT("="), TEXT(""));

	return Base64;
}

/**
 * SHA-256 implementation based on RFC 6234.
 *
 * This is a complete, standalone implementation of SHA-256 hashing required for PKCE
 * (Proof Key for Code Exchange) in OAuth 2.0. Unreal Engine doesn't provide SHA-256
 * natively, so we implement it here to properly generate the code_challenge from the
 * code_verifier.
 *
 * IMPORTANT: This MUST be SHA-256, not SHA-1. OAuth servers will reject the token
 * exchange if the hash doesn't match.
 */
namespace SHA256Impl
{
	/** SHA-256 round constants (first 32 bits of the fractional parts of the cube roots of the first 64 primes) */
	static constexpr uint32 K[64] = {
		0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
		0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
		0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
		0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
		0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
		0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
		0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
	};

	/** Rotate right operation */
	inline uint32 ROTR(uint32 x, uint32 n) { return (x >> n) | (x << (32 - n)); }

	/** SHA-256 Ch(oose) function: (x AND y) XOR (NOT x AND z) */
	inline uint32 CH(uint32 x, uint32 y, uint32 z) { return (x & y) ^ (~x & z); }

	/** SHA-256 Maj(ority) function: (x AND y) XOR (x AND z) XOR (y AND z) */
	inline uint32 MAJ(uint32 x, uint32 y, uint32 z) { return (x & y) ^ (x & z) ^ (y & z); }

	/** SHA-256 Sigma0 function (uppercase) */
	inline uint32 EP0(uint32 x) { return ROTR(x, 2) ^ ROTR(x, 13) ^ ROTR(x, 22); }

	/** SHA-256 Sigma1 function (uppercase) */
	inline uint32 EP1(uint32 x) { return ROTR(x, 6) ^ ROTR(x, 11) ^ ROTR(x, 25); }

	/** SHA-256 sigma0 function (lowercase) */
	inline uint32 SIG0(uint32 x) { return ROTR(x, 7) ^ ROTR(x, 18) ^ (x >> 3); }

	/** SHA-256 sigma1 function (lowercase) */
	inline uint32 SIG1(uint32 x) { return ROTR(x, 17) ^ ROTR(x, 19) ^ (x >> 10); }

	/**
	 * SHA-256 compression function.
	 * Processes a single 512-bit (64-byte) block.
	 *
	 * @param State The current hash state (8 x 32-bit words)
	 * @param Block The 512-bit message block to process
	 */
	void Transform(uint32 State[8], const uint8 Block[64])
	{
		uint32 W[64];  // Message schedule array
		uint32 A, B, C, D, E, F, G, H, T1, T2;  // Working variables

		// Prepare message schedule: first 16 words are copied from block (big-endian)
		for (int i = 0; i < 16; i++)
		{
			W[i] = (Block[i * 4] << 24) | (Block[i * 4 + 1] << 16) | (Block[i * 4 + 2] << 8) | Block[i * 4 + 3];
		}

		// Extend the first 16 words into the remaining 48 words of the message schedule
		for (int i = 16; i < 64; i++)
		{
			W[i] = SIG1(W[i - 2]) + W[i - 7] + SIG0(W[i - 15]) + W[i - 16];
		}

		// Initialize working variables with current hash state
		A = State[0]; B = State[1]; C = State[2]; D = State[3];
		E = State[4]; F = State[5]; G = State[6]; H = State[7];

		// Main compression loop: 64 rounds
		for (int i = 0; i < 64; i++)
		{
			T1 = H + EP1(E) + CH(E, F, G) + K[i] + W[i];
			T2 = EP0(A) + MAJ(A, B, C);
			H = G; G = F; F = E; E = D + T1;
			D = C; C = B; B = A; A = T1 + T2;
		}

		// Add the compressed chunk to the current hash value
		State[0] += A; State[1] += B; State[2] += C; State[3] += D;
		State[4] += E; State[5] += F; State[6] += G; State[7] += H;
	}

	/**
	 * Compute SHA-256 hash of input data.
	 *
	 * @param Data Pointer to input data bytes
	 * @param Length Length of input data in bytes
	 * @param Output Buffer to receive 32-byte hash output
	 */
	void ComputeHash(const uint8* Data, int32 Length, uint8 Output[32])
	{
		// Initialize hash state with SHA-256 initial hash values
		// (first 32 bits of the fractional parts of the square roots of the first 8 primes)
		uint32 State[8] = {
			0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
			0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
		};

		uint8 Block[64];
		int32 BlockLen = 0;
		uint64 TotalLen = 0;

		// Process input data in 512-bit (64-byte) blocks
		for (int32 i = 0; i < Length; i++)
		{
			Block[BlockLen++] = Data[i];
			TotalLen++;

			// When we have a full block, process it
			if (BlockLen == 64)
			{
				Transform(State, Block);
				BlockLen = 0;
			}
		}

		// Add SHA-256 padding: a single '1' bit (0x80 byte) followed by zeros
		Block[BlockLen++] = 0x80;

		// If there's not enough room for the length (8 bytes), pad and process this block
		if (BlockLen > 56)
		{
			while (BlockLen < 64) Block[BlockLen++] = 0;
			Transform(State, Block);
			BlockLen = 0;
		}

		// Pad with zeros up to the last 8 bytes
		while (BlockLen < 56) Block[BlockLen++] = 0;

		// Append message length in bits as big-endian 64-bit integer
		uint64 BitLen = TotalLen * 8;
		for (int i = 7; i >= 0; i--)
		{
			Block[56 + i] = BitLen & 0xFF;
			BitLen >>= 8;
		}
		Transform(State, Block);

		// Convert final hash state to output bytes (big-endian format)
		for (int i = 0; i < 8; i++)
		{
			Output[i * 4] = (State[i] >> 24) & 0xFF;
			Output[i * 4 + 1] = (State[i] >> 16) & 0xFF;
			Output[i * 4 + 2] = (State[i] >> 8) & 0xFF;
			Output[i * 4 + 3] = State[i] & 0xFF;
		}
	}
} // namespace SHA256Impl

TArray<uint8> UWorkOSAuthPKCE::ComputeSHA256(const FString& Input)
{
	// Convert string to UTF-8 bytes
	FTCHARToUTF8 UTF8String(*Input);
	const uint8* Data = reinterpret_cast<const uint8*>(UTF8String.Get());
	int32 DataLength = UTF8String.Length();

	// Compute SHA-256 hash
	TArray<uint8> Hash;
	Hash.SetNumUninitialized(32);
	SHA256Impl::ComputeHash(Data, DataLength, Hash.GetData());

	return Hash;
}

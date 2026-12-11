// Copyright 2026 Arvikasoft.

#include "WorkOSAuthRedirectHandler.h"
#include "WorkOSAuthConfig.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "IPAddress.h"

DEFINE_LOG_CATEGORY_STATIC(LogWorkOSAuthRedirect, Log, All);

bool UWorkOSAuthRedirectHandler::StartListening(int32& OutPort, FString& OutErrorMessage)
{
	if (bIsListening)
	{
		OutErrorMessage = TEXT("Already listening");
		return false;
	}

	// Try ports 4000-4010
	for (int32 Port = MinPort; Port <= MaxPort; Port++)
	{
		if (TryBindPort(Port))
		{
			bIsListening = true;
			CurrentPort = Port;
			OutPort = Port;

			UE_LOG(LogWorkOSAuthRedirect, Log,
				TEXT("Started listening on port %d"),
				Port
			);

			return true;
		}
	}

	OutErrorMessage = FString::Printf(
		TEXT("Failed to bind to any port in range %d-%d"),
		MinPort,
		MaxPort
	);

	UE_LOG(LogWorkOSAuthRedirect, Error, TEXT("%s"), *OutErrorMessage);

	return false;
}

void UWorkOSAuthRedirectHandler::StopListening()
{
	if (!bIsListening)
	{
		return;
	}

	// Close listener socket
	if (ListenerSocket)
	{
		ListenerSocket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(ListenerSocket);
		ListenerSocket = nullptr;
	}

	bIsListening = false;
	CurrentPort = 0;
	TimeWaiting = 0.0f;

	UE_LOG(LogWorkOSAuthRedirect, Log, TEXT("Stopped listening"));
}

void UWorkOSAuthRedirectHandler::SimulateCallback(const FString& CallbackURL)
{
	UE_LOG(LogWorkOSAuthRedirect, Log,
		TEXT("Simulating callback with URL: %s"),
		*CallbackURL
	);

	HandleRequest(CallbackURL);
}

void UWorkOSAuthRedirectHandler::Tick(float DeltaTime)
{
	if (!bIsListening || !ListenerSocket)
	{
		return;
	}

	TimeWaiting += DeltaTime;

	// Check for timeout
	if (TimeWaiting >= MaxWaitTime)
	{
		UE_LOG(LogWorkOSAuthRedirect, Warning,
			TEXT("Timeout waiting for OAuth callback after %.0f seconds"),
			TimeWaiting
		);
		StopListening();
		return;
	}

	// Check for incoming connections
	CheckForConnections();
}

bool UWorkOSAuthRedirectHandler::TryBindPort(int32 Port)
{
	UE_LOG(LogWorkOSAuthRedirect, Log,
		TEXT("Attempting to bind to port %d"),
		Port
	);

	// Get socket subsystem
	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!SocketSubsystem)
	{
		UE_LOG(LogWorkOSAuthRedirect, Error, TEXT("Socket subsystem not available"));
		return false;
	}

	// Create socket
	ListenerSocket = SocketSubsystem->CreateSocket(NAME_Stream, TEXT("WorkOSAuthCallback"), false);
	if (!ListenerSocket)
	{
		UE_LOG(LogWorkOSAuthRedirect, Error, TEXT("Failed to create socket"));
		return false;
	}

	// Set socket options
	ListenerSocket->SetReuseAddr(true);
	ListenerSocket->SetNonBlocking(true);

	// Create address (127.0.0.1:Port)
	TSharedRef<FInternetAddr> Addr = SocketSubsystem->CreateInternetAddr();
	bool bIsValid;
	Addr->SetIp(TEXT("127.0.0.1"), bIsValid);
	if (!bIsValid)
	{
		UE_LOG(LogWorkOSAuthRedirect, Error, TEXT("Invalid IP address"));
		SocketSubsystem->DestroySocket(ListenerSocket);
		ListenerSocket = nullptr;
		return false;
	}
	Addr->SetPort(Port);

	// Bind to address
	if (!ListenerSocket->Bind(*Addr))
	{
		UE_LOG(LogWorkOSAuthRedirect, Warning,
			TEXT("Failed to bind to port %d (may be in use)"),
			Port
		);
		SocketSubsystem->DestroySocket(ListenerSocket);
		ListenerSocket = nullptr;
		return false;
	}

	// Start listening (backlog of 1 connection)
	if (!ListenerSocket->Listen(1))
	{
		UE_LOG(LogWorkOSAuthRedirect, Error,
			TEXT("Failed to start listening on port %d"),
			Port
		);
		SocketSubsystem->DestroySocket(ListenerSocket);
		ListenerSocket = nullptr;
		return false;
	}

	UE_LOG(LogWorkOSAuthRedirect, Log,
		TEXT("Successfully bound to port %d"),
		Port
	);

	return true;
}

void UWorkOSAuthRedirectHandler::CheckForConnections()
{
	if (!ListenerSocket)
	{
		return;
	}

	// Check for pending connections
	bool bHasPendingConnection = false;
	if (ListenerSocket->HasPendingConnection(bHasPendingConnection) && bHasPendingConnection)
	{
		UE_LOG(LogWorkOSAuthRedirect, Log, TEXT("Incoming connection detected"));

		// Accept connection
		FSocket* ConnectionSocket = ListenerSocket->Accept(TEXT("WorkOSAuthConnection"));
		if (ConnectionSocket)
		{
			HandleConnection(ConnectionSocket);

			// Close connection socket
			ConnectionSocket->Close();
			ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(ConnectionSocket);
		}
	}
}

void UWorkOSAuthRedirectHandler::HandleConnection(FSocket* ConnectionSocket)
{
	if (!ConnectionSocket)
	{
		return;
	}

	UE_LOG(LogWorkOSAuthRedirect, Log, TEXT("Handling incoming connection"));

	// Accumulate the HTTP request across multiple Recv() calls. The listener
	// socket is non-blocking and the request line (GET /?code=...&state=...) can
	// be split across several TCP segments (proxies/AV, long org-scoped query
	// strings). Reading a single Recv() risks truncating the request line and
	// silently failing an otherwise-valid callback. Loop until we have seen the
	// end-of-headers marker (\r\n\r\n) or hit a hard byte cap / overall timeout.
	constexpr int32 ChunkSize = 4096;
	constexpr int32 MaxRequestBytes = 64 * 1024; // hard cap to bound memory
	const double DeadlineSeconds = FPlatformTime::Seconds() + 5.0; // overall timeout

	TArray<uint8> Accumulated;
	uint8 Chunk[ChunkSize];
	bool bSawHeaderEnd = false;

	while (Accumulated.Num() < MaxRequestBytes && FPlatformTime::Seconds() < DeadlineSeconds)
	{
		int32 BytesRead = 0;
		const bool bRecvOk = ConnectionSocket->Recv(Chunk, ChunkSize, BytesRead);

		if (bRecvOk && BytesRead > 0)
		{
			Accumulated.Append(Chunk, BytesRead);

			// Look for the end-of-headers marker. The request line lives in the
			// headers, so once we have the full header block we can parse.
			for (int32 i = 3; i < Accumulated.Num(); i++)
			{
				if (Accumulated[i - 3] == '\r' && Accumulated[i - 2] == '\n' &&
					Accumulated[i - 1] == '\r' && Accumulated[i] == '\n')
				{
					bSawHeaderEnd = true;
					break;
				}
			}

			if (bSawHeaderEnd)
			{
				break;
			}
		}
		else if (bRecvOk && BytesRead == 0)
		{
			// No data yet on the non-blocking socket — wait briefly for more
			// before retrying rather than treating it as a hard failure.
			ConnectionSocket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(100));
		}
		else
		{
			// Recv() failed (connection closed / error). Stop and parse whatever
			// we have — a complete single-segment request will still parse here.
			break;
		}
	}

	if (Accumulated.Num() > 0)
	{
		// Convert to string
		FString RequestData = FString(Accumulated.Num(), (const ANSICHAR*)Accumulated.GetData());

		UE_LOG(LogWorkOSAuthRedirect, Verbose, TEXT("Received HTTP request:\n%s"), *RequestData);

		// Parse request
		FString CallbackURL;
		bool bSuccess = ParseHTTPRequest(RequestData, CallbackURL);

		// Send response to browser
		SendHTTPResponse(ConnectionSocket, bSuccess);

		// Handle callback
		if (bSuccess)
		{
			HandleRequest(CallbackURL);
		}
	}
	else
	{
		UE_LOG(LogWorkOSAuthRedirect, Warning, TEXT("Failed to read from connection"));
	}
}

bool UWorkOSAuthRedirectHandler::ParseHTTPRequest(const FString& RequestData, FString& OutCallbackURL)
{
	// Split into lines
	TArray<FString> Lines;
	RequestData.ParseIntoArrayLines(Lines);

	if (Lines.Num() == 0)
	{
		UE_LOG(LogWorkOSAuthRedirect, Warning, TEXT("Empty HTTP request"));
		return false;
	}

	// Parse first line: "GET /path?query HTTP/1.1"
	FString FirstLine = Lines[0];
	UE_LOG(LogWorkOSAuthRedirect, Log, TEXT("HTTP request line: %s"), *FirstLine);

	// Check if it's a GET request
	if (!FirstLine.StartsWith(TEXT("GET ")))
	{
		UE_LOG(LogWorkOSAuthRedirect, Warning, TEXT("Not a GET request"));
		return false;
	}

	// Extract path and query
	// Format: "GET /?code=abc&state=xyz HTTP/1.1"
	int32 SpaceIndex1, SpaceIndex2;
	if (FirstLine.FindChar(' ', SpaceIndex1) && FirstLine.FindLastChar(' ', SpaceIndex2) && SpaceIndex2 > SpaceIndex1)
	{
		FString PathAndQuery = FirstLine.Mid(SpaceIndex1 + 1, SpaceIndex2 - SpaceIndex1 - 1);

		UE_LOG(LogWorkOSAuthRedirect, Log, TEXT("Path and query: %s"), *PathAndQuery);

		// Build full callback URL
		OutCallbackURL = FString::Printf(TEXT("http://localhost:%d%s"), CurrentPort, *PathAndQuery);

		UE_LOG(LogWorkOSAuthRedirect, Log, TEXT("Parsed callback URL: %s"), *OutCallbackURL);

		return true;
	}

	UE_LOG(LogWorkOSAuthRedirect, Warning, TEXT("Failed to parse HTTP request line"));
	return false;
}

void UWorkOSAuthRedirectHandler::SendHTTPResponse(FSocket* ConnectionSocket, bool bSuccess)
{
	if (!ConnectionSocket)
	{
		return;
	}

	// Build HTML response
	FString HtmlBody;
	if (bSuccess)
	{
		HtmlBody = TEXT(
			"<!DOCTYPE html>\n"
			"<html lang=\"en\">\n"
			"<head>\n"
			"    <meta charset=\"UTF-8\">\n"
			"    <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n"
			"    <title>TurboTwin - Authentication Successful</title>\n"
			"    <style>\n"
			"        :root {\n"
			"            font-family: Inter, system-ui, Avenir, Helvetica, Arial, sans-serif;\n"
			"            line-height: 1.5;\n"
			"            font-weight: 400;\n"
			"            color-scheme: light dark;\n"
			"            color: rgba(255, 255, 255, 0.87);\n"
			"            background-color: #242424;\n"
			"            font-synthesis: none;\n"
			"            text-rendering: optimizeLegibility;\n"
			"            -webkit-font-smoothing: antialiased;\n"
			"            -moz-osx-font-smoothing: grayscale;\n"
			"            -webkit-text-size-adjust: 100%;\n"
			"        }\n"
			"        body {\n"
			"            margin: 0;\n"
			"            display: flex;\n"
			"            place-items: center;\n"
			"            min-width: 320px;\n"
			"            min-height: 100vh;\n"
			"        }\n"
			"        .container {\n"
			"            width: 100%;\n"
			"            text-align: center;\n"
			"            padding: 2rem;\n"
			"        }\n"
			"        h1 {\n"
			"            font-size: 3.2em;\n"
			"            line-height: 1.1;\n"
			"            color: #4CAF50;\n"
			"            margin-bottom: 1rem;\n"
			"        }\n"
			"        p {\n"
			"            font-size: 1.2em;\n"
			"            margin: 0.5rem 0;\n"
			"        }\n"
			"        @media (prefers-color-scheme: light) {\n"
			"            :root {\n"
			"                color: #213547;\n"
			"                background-color: #ffffff;\n"
			"            }\n"
			"            h1 { color: #4CAF50; }\n"
			"        }\n"
			"    </style>\n"
			"</head>\n"
			"<body>\n"
			"    <div class=\"container\">\n"
			"        <h1>✓ Authentication Successful!</h1>\n"
			"        <p>You have successfully authenticated with TurboTwin.</p>\n"
			"        <p style=\"opacity: 0.6; font-size: 0.9em;\">This window will close automatically...</p>\n"
			"    </div>\n"
			"    <script>setTimeout(function() { window.close(); }, 500);</script>\n"
			"</body>\n"
			"</html>"
		);
	}
	else
	{
		HtmlBody = TEXT(
			"<!DOCTYPE html>\n"
			"<html lang=\"en\">\n"
			"<head>\n"
			"    <meta charset=\"UTF-8\">\n"
			"    <meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n"
			"    <title>TurboTwin - Authentication Failed</title>\n"
			"    <style>\n"
			"        :root {\n"
			"            font-family: Inter, system-ui, Avenir, Helvetica, Arial, sans-serif;\n"
			"            line-height: 1.5;\n"
			"            font-weight: 400;\n"
			"            color-scheme: light dark;\n"
			"            color: rgba(255, 255, 255, 0.87);\n"
			"            background-color: #242424;\n"
			"            font-synthesis: none;\n"
			"            text-rendering: optimizeLegibility;\n"
			"            -webkit-font-smoothing: antialiased;\n"
			"            -moz-osx-font-smoothing: grayscale;\n"
			"            -webkit-text-size-adjust: 100%;\n"
			"        }\n"
			"        body {\n"
			"            margin: 0;\n"
			"            display: flex;\n"
			"            place-items: center;\n"
			"            min-width: 320px;\n"
			"            min-height: 100vh;\n"
			"        }\n"
			"        .container {\n"
			"            width: 100%;\n"
			"            text-align: center;\n"
			"            padding: 2rem;\n"
			"        }\n"
			"        h1 {\n"
			"            font-size: 3.2em;\n"
			"            line-height: 1.1;\n"
			"            color: #f44336;\n"
			"            margin-bottom: 1rem;\n"
			"        }\n"
			"        p {\n"
			"            font-size: 1.2em;\n"
			"            margin: 0.5rem 0;\n"
			"        }\n"
			"        @media (prefers-color-scheme: light) {\n"
			"            :root {\n"
			"                color: #213547;\n"
			"                background-color: #ffffff;\n"
			"            }\n"
			"            h1 { color: #f44336; }\n"
			"        }\n"
			"    </style>\n"
			"</head>\n"
			"<body>\n"
			"    <div class=\"container\">\n"
			"        <h1>✗ Authentication Failed</h1>\n"
			"        <p>There was an error during authentication to TurboTwin.</p>\n"
			"        <p>Please close this window and try again.</p>\n"
			"    </div>\n"
			"</body>\n"
			"</html>"
		);
	}

	// Build HTTP response
	FString HttpResponse = FString::Printf(
		TEXT("HTTP/1.1 200 OK\r\n")
		TEXT("Content-Type: text/html; charset=utf-8\r\n")
		TEXT("Content-Length: %d\r\n")
		TEXT("Connection: close\r\n")
		TEXT("\r\n")
		TEXT("%s"),
		HtmlBody.Len(),
		*HtmlBody
	);

	// Convert to ANSI for sending
	FTCHARToUTF8 Converter(*HttpResponse);
	const char* ResponseData = Converter.Get();
	int32 ResponseLength = Converter.Length();

	// Send response
	int32 BytesSent = 0;
	if (ConnectionSocket->Send((const uint8*)ResponseData, ResponseLength, BytesSent))
	{
		UE_LOG(LogWorkOSAuthRedirect, Log,
			TEXT("Sent HTTP response (%d bytes)"),
			BytesSent
		);
	}
	else
	{
		UE_LOG(LogWorkOSAuthRedirect, Warning, TEXT("Failed to send HTTP response"));
	}
}

void UWorkOSAuthRedirectHandler::HandleRequest(const FString& RequestURL)
{
	UE_LOG(LogWorkOSAuthRedirect, Log,
		TEXT("Handling request: %s"),
		*RequestURL
	);

	// Parse callback URL
	FString AuthorizationCode;
	FString State;
	FString Error;
	FString ErrorDescription;

	bool bSuccess = UWorkOSAuthURLBuilder::ParseCallbackURL(
		RequestURL,
		AuthorizationCode,
		State,
		Error,
		ErrorDescription
	);

	// Trigger callback delegate
	if (OnCallbackReceived.IsBound())
	{
		OnCallbackReceived.Execute(
			bSuccess,
			AuthorizationCode,
			State,
			Error,
			ErrorDescription
		);
	}

	// Log result (HTTP response is sent by HandleConnection when called from HTTP server)
	if (bSuccess)
	{
		UE_LOG(LogWorkOSAuthRedirect, Log,
			TEXT("Successfully received authorization code")
		);
	}
	else
	{
		UE_LOG(LogWorkOSAuthRedirect, Error,
			TEXT("OAuth error: %s - %s"),
			*Error,
			*ErrorDescription
		);
	}
}

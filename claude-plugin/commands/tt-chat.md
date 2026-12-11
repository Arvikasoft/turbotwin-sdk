---
description: Send messages and query chat history
allowed-tools: [mcp__turbotwin, mcp__plugin_turbotwin_turbotwin]
---

# Chat

Send and receive messages in TurboTwin multiplayer sessions.

## Steps

### View recent messages

```
get_recent_messages {count: 20}
```

### Search chat history

```
search_chat_history {query: "temperature", sessionId: "1"}
```

### Send a message

```
send_chat_message {sessionId: "1", content: "I found an issue with sensor-42's readings"}
```

### Query historical chat (temporal)

```
query_chat_history {timeRange: "last 24 hours"}
```

**Note:** `send_chat_message` requires an active multiplayer session. Use `list_my_sessions` to see available sessions, or `create_session` to start a new one.

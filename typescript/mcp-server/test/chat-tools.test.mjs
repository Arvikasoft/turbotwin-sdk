/**
 * Chat lines name the sender by the row's senderName and tag only agents.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';

const { createChatTools } = await import('../src/tools/chat-tools.ts');

test('get_recent_messages names the sender and tags only agents', async () => {
  const row = (content, senderName, tag, at) => ({ sessionId: 1n, content, senderName, senderActorType: { tag }, createdAt: BigInt(at) });
  const tools = createChatTools({
    connections: { multiplayer: { db: { my_chat_messages: { iter: () => [row('hi', 'Ada', 'Player', 1), row('hello', 'Bot', 'Agent', 2)] } } } },
  });
  const out = await tools.find((t) => t.name === 'get_recent_messages').handler({});
  const text = out.content[0].text;
  assert.match(text, /\] Ada: hi$/m);
  assert.match(text, /\] Bot \[Agent\]: hello$/m);
});

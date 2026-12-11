/**
 * Hello Agent - A minimal agent that responds to chat messages
 *
 * Demonstrates extending BaseAgent with custom tools and system prompt.
 */

import { HumanMessage, SystemMessage } from '@langchain/core/messages';
import type { StructuredToolInterface } from '@langchain/core/tools';
import {
  BaseAgent,
  createTwinTools,
  createMultiplayerTools,
  getAgentPresenceId,
  type SpacetimeConnections,
  type AgentRunnerConfig,
} from '@turbotwin/agent-sdk';

export class HelloAgent extends BaseAgent {
  private unsubscribeChat: (() => void) | null = null;

  constructor(connections: SpacetimeConnections, config: AgentRunnerConfig) {
    super(
      {
        name: 'hello-agent',
        description: 'A minimal example agent that greets users and answers questions about twins.',
        enabled: true,
        llm: {
          apiKey: config.openaiApiKey,
          // No literal fallback: the SDK's own default is the model that is
          // actually priced and weighted for billing. A stale literal here
          // meters at the unknown-model fallback weight.
          model: config.openaiModel,
          temperature: 0,
        },
      },
      connections,
    );
  }

  protected getSystemPrompt(): string {
    return [
      'You are Hello Agent, a helpful assistant for the TurboTwin digital-twin platform.',
      'You can look up digital twins, list telemetry data, and see who is online.',
      'Keep responses concise and informative.',
    ].join('\n');
  }

  protected getTools(): StructuredToolInterface[] {
    return [
      ...createTwinTools(this.connections),
      ...createMultiplayerTools(this.connections),
    ];
  }

  async start(): Promise<void> {
    if (this.running) return;

    this.initialize();
    this.running = true;

    // Subscribe to chat — SDK handles filtering and logging
    this.unsubscribeChat = this.subscribeToChatMessages();

    console.log('[hello-agent] Agent started');
  }

  async stop(): Promise<void> {
    if (!this.running) return;

    this.unsubscribeChat?.();
    this.unsubscribeChat = null;

    this.running = false;
    console.log('[hello-agent] Agent stopped');
  }

  /**
   * Handle an incoming chat message (called by BaseAgent.subscribeToChatMessages)
   */
  protected async onChatMessage(
    sessionId: bigint,
    content: string,
  ): Promise<void> {
    if (!this.agent) return;

    const presenceId = getAgentPresenceId();
    if (!presenceId) return;

    const threadId = this.generateThreadId(`chat-${sessionId}`);

    const result = await this.agent.invoke(
      {
        messages: [
          new SystemMessage(this.getSystemPromptWithMemory()),
          new HumanMessage(content),
        ],
      },
      { configurable: { thread_id: threadId } },
    );

    this.recordActivity();

    const messages = result.messages;
    const lastMessage = messages[messages.length - 1];
    const reply =
      typeof lastMessage.content === 'string'
        ? lastMessage.content
        : JSON.stringify(lastMessage.content);

    await this.sendChat(presenceId, sessionId, reply);
  }
}

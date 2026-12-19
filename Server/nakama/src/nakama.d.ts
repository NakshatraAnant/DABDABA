// Types for the parts of the Nakama 3.x JavaScript runtime this module uses (DECISIONS.md D-049).
// They follow heroiclabs/nakama-common `index.d.ts`; only the members we call are declared, so the
// compiler stops us from relying on an API we have not checked against the runtime.

declare namespace nkruntime {
	interface Context {
		env: { [key: string]: string };
		executionMode: string;
		node: string;
		headers?: { [key: string]: string[] };
		queryParams?: { [key: string]: string[] };
		userId?: string;
		username?: string;
		vars?: { [key: string]: string };
		userSessionExp?: number;
		sessionId?: string;
		clientIp?: string;
		clientPort?: string;
		matchId?: string;
		lang?: string;
	}

	interface Logger {
		info(format: string, ...params: unknown[]): void;
		warn(format: string, ...params: unknown[]): void;
		error(format: string, ...params: unknown[]): void;
		debug(format: string, ...params: unknown[]): void;
		withField?(key: string, value: string): Logger;
		withFields?(fields: { [key: string]: string }): Logger;
	}

	interface HttpResponse {
		code: number;
		headers: { [key: string]: string[] };
		body: string;
	}

	type SqlRow = { [column: string]: unknown };

	interface ValidatedPurchase {
		userId?: string;
		productId?: string;
		transactionId?: string;
		store?: string;
		purchaseTime?: number;
		createTime?: number;
		updateTime?: number;
		refundTime?: number;
		providerResponse?: string;
		environment?: string;
		seenBefore?: boolean;
	}

	interface ValidatePurchaseResponse {
		validatedPurchases?: ValidatedPurchase[];
	}

	interface PurchaseValidationOverridesGoogle {
		clientEmail: string;
		privateKey: string;
	}

	interface Account {
		user: { userId: string; username: string; createTime?: number };
	}

	interface Nakama {
		sqlQuery(query: string, parameters?: unknown[]): SqlRow[];
		sqlExec(query: string, parameters?: unknown[]): { rowsAffected: number };
		httpRequest(
			url: string,
			method: 'get' | 'post' | 'put' | 'patch' | 'delete' | 'head',
			headers?: { [key: string]: string },
			body?: string,
			timeout?: number,
			insecure?: boolean,
		): HttpResponse;
		uuidv4(): string;
		jwtGenerate(algorithm: 'HS256' | 'RS256', signingKey: string, claims: { [key: string]: unknown }): string;
		notificationSend(
			userId: string,
			subject: string,
			content: { [key: string]: unknown },
			code: number,
			senderId?: string | null,
			persistent?: boolean,
		): void;
		purchaseValidateGoogle(
			userId: string,
			receipt: string,
			persist?: boolean,
			overrides?: PurchaseValidationOverridesGoogle,
		): ValidatePurchaseResponse;
		accountGetId(userId: string): Account;
		accountDeleteId(userId: string, recorded?: boolean): void;
		usersBanId(userIds: string[]): void;
		usersUnbanId(userIds: string[]): void;
		/** State 0 lists people who both accepted; pages of up to 100. */
		friendsList(userId: string, limit?: number, state?: number, cursor?: string): { friends?: { user?: { userId: string }; state?: number }[]; cursor?: string };
	}

	type RpcFunction = (ctx: Context, logger: Logger, nk: Nakama, payload: string) => string | void;

	interface EnvelopeChannelMessageSend {
		channelMessageSend: { channelId: string; content: string };
	}

	/** type: 1 room, 2 direct message, 3 group. */
	interface EnvelopeChannelJoin {
		channelJoin: { target: string; type: number; persistence: boolean; hidden: boolean };
	}

	type RtBeforeHookFunction<T> = (ctx: Context, logger: Logger, nk: Nakama, envelope: T) => T | void;

	type PurchaseNotificationGoogleFunction = (
		ctx: Context,
		logger: Logger,
		nk: Nakama,
		purchase: ValidatedPurchase,
		providerPayload: string,
	) => void;

	interface Initializer {
		registerRpc(id: string, func: RpcFunction): void;
		registerRtBefore(id: 'ChannelJoin', func: RtBeforeHookFunction<EnvelopeChannelJoin>): void;
		registerRtBefore(id: 'ChannelMessageSend', func: RtBeforeHookFunction<EnvelopeChannelMessageSend>): void;
		registerPurchaseNotificationGoogle(func: PurchaseNotificationGoogleFunction): void;
	}

	type InitModule = (ctx: Context, logger: Logger, nk: Nakama, initializer: Initializer) => void;
}

declare module '*.sql' {
	const text: string;
	export default text;
}

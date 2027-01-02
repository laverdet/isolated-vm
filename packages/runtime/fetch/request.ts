/* eslint-disable @typescript-eslint/no-base-to-string */
/* eslint-disable @typescript-eslint/restrict-template-expressions */
// https://fetch.spec.whatwg.org/#request-class
import type { BodyInit, BodyOwner } from "./body.js";
import type { AbortSignal } from "@isolated-vm/runtime/dom/abort";
import type { Blob } from "@isolated-vm/runtime/fileapi";
import type { ReadableStream } from "@isolated-vm/runtime/streams";
import type { FormData } from "@isolated-vm/runtime/xhr";
import { Boolean, StringCharCodeAt, StringToUpperCase, StringToWellFormed, TypeError, kEmptyObject } from "@isolated-vm/intrinsics";
import { createDependentAbortSignal } from "@isolated-vm/runtime/dom/abort";
import { isAbortSignal } from "@isolated-vm/runtime/dom/abort/brand";
import { promiseTry } from "@isolated-vm/runtime/streams/utility";
import { InternalParameter, assertDictionary, coerceByteString, coerceEnum, defineInterface, requireArguments } from "@isolated-vm/runtime/webidl";
import { url } from "isolated-vm:runtime";
import { cloneBody, consumeArrayBuffer, consumeBlob, consumeBytes, consumeFormData, consumeJson, consumeText, consumeTextStream, convertBodyInit, extractBody, isBodyUnusable, isBodyUsed, proxyBody } from "./body.js";
import { Headers, appendHeader, cloneHeadersInternal, convertHeadersInit, createHeadersInternal, fillHeaders, getHeader } from "./headers.js";
import { isHttpTokenCode } from "./http.js";

const { parse } = url;

// https://fetch.spec.whatwg.org/#requestinfo
export type RequestInfo = Request | string;

// https://fetch.spec.whatwg.org/#request-class
const kReferrerPolicies = [
	"", "no-referrer", "no-referrer-when-downgrade", "same-origin", "origin", "strict-origin",
	"origin-when-cross-origin", "strict-origin-when-cross-origin", "unsafe-url",
] as const;
const kCaches = [ "default", "no-store", "reload", "no-cache", "force-cache", "only-if-cached" ] as const;
const kCredentials = [ "omit", "same-origin", "include" ] as const;
const kDuplexes = [ "half" ] as const;
const kModes = [ "navigate", "same-origin", "no-cors", "cors" ] as const;
const kPriorities = [ "high", "low", "auto" ] as const;
const kRedirects = [ "follow", "error", "manual" ] as const;

export type ReferrerPolicy = typeof kReferrerPolicies[number];
export type RequestCache = typeof kCaches[number];
export type RequestCredentials = typeof kCredentials[number];
export type RequestDuplex = typeof kDuplexes[number];
export type RequestMode = typeof kModes[number];
export type RequestPriority = typeof kPriorities[number];
export type RequestRedirect = typeof kRedirects[number];

// https://fetch.spec.whatwg.org/#requestinit
export interface RequestInit {
	body?: BodyInit | null;
	cache?: RequestCache;
	credentials?: RequestCredentials;
	duplex?: RequestDuplex;
	headers?: Iterable<readonly [ string, string ]> | Record<string, string>;
	integrity?: string;
	keepalive?: boolean;
	method?: string;
	mode?: RequestMode;
	priority?: RequestPriority;
	redirect?: RequestRedirect;
	referrer?: string;
	referrerPolicy?: ReferrerPolicy;
	signal?: AbortSignal | null;
	window?: null;
}

/**
 * State of a `Request`. There is no document, origin or cache here, so most of what would say how a
 * browser makes the request is only kept to be read back.
 * @internal
 */
// https://fetch.spec.whatwg.org/#concept-request
export interface RequestInternal extends BodyOwner {
	method: string;
	/** Serialized, with its fragment */
	url: string;
	cache: RequestCache;
	credentials: RequestCredentials;
	integrity: string;
	keepalive: boolean;
	mode: RequestMode;
	redirect: RequestRedirect;
	/** Nothing is a referrer but the client, which there isn't one of */
	referrer: "client" | "no-referrer";
	referrerPolicy: ReferrerPolicy;
	signal: AbortSignal;
}

/** A converted `RequestInit`, whose members are `undefined` when they weren't given. */
interface ConvertedRequestInit {
	body: BodyInit | null | undefined;
	cache: RequestCache | undefined;
	credentials: RequestCredentials | undefined;
	duplex: RequestDuplex | undefined;
	/** A list from `convertHeadersInit` */
	headers: string[] | undefined;
	integrity: string | undefined;
	keepalive: boolean | undefined;
	method: string | undefined;
	mode: RequestMode | undefined;
	priority: RequestPriority | undefined;
	redirect: RequestRedirect | undefined;
	referrer: string | undefined;
	referrerPolicy: ReferrerPolicy | undefined;
	signal: AbortSignal | null | undefined;
	window: unknown;
}

// https://webidl.spec.whatwg.org/#es-dictionary
/** Converts a `RequestInit`, whose members are read in lexicographical order. */
function convertRequestInit(init: unknown): ConvertedRequestInit {
	assertDictionary(init);
	const {
		body, cache, credentials, duplex, headers, integrity, keepalive, method, mode, priority, redirect, referrer,
		referrerPolicy, signal, window,
	} = init ?? kEmptyObject;
	if (signal != null && !isAbortSignal(signal)) {
		throw new TypeError("Provided value is not of type 'AbortSignal'");
	}
	return {
		body: body == null ? body : convertBodyInit(body),
		cache: cache === undefined ? undefined : coerceEnum(cache, kCaches),
		credentials: credentials === undefined ? undefined : coerceEnum(credentials, kCredentials),
		duplex: duplex === undefined ? undefined : coerceEnum(duplex, kDuplexes),
		headers: headers === undefined ? undefined : convertHeadersInit(headers),
		integrity: integrity === undefined ? undefined : `${integrity}`,
		keepalive: keepalive === undefined ? undefined : Boolean(keepalive),
		method: method === undefined ? undefined : coerceByteString(method),
		mode: mode === undefined ? undefined : coerceEnum(mode, kModes),
		priority: priority === undefined ? undefined : coerceEnum(priority, kPriorities),
		redirect: redirect === undefined ? undefined : coerceEnum(redirect, kRedirects),
		referrer: referrer === undefined ? undefined : StringToWellFormed(`${referrer}`),
		referrerPolicy: referrerPolicy === undefined ? undefined : coerceEnum(referrerPolicy, kReferrerPolicies),
		signal,
		window,
	};
}

/** Whether any member of a converted `RequestInit` was given. */
function isInitEmpty(init: ConvertedRequestInit): boolean {
	return (
		init.body === undefined && init.cache === undefined && init.credentials === undefined &&
		init.duplex === undefined && init.headers === undefined && init.integrity === undefined &&
		init.keepalive === undefined && init.method === undefined && init.mode === undefined &&
		init.priority === undefined && init.redirect === undefined && init.referrer === undefined &&
		init.referrerPolicy === undefined && init.signal === undefined && init.window === undefined
	);
}

// https://fetch.spec.whatwg.org/#concept-method-normalize
/** Validates a method, and returns it in uppercase if it is one of the common ones. */
function normalizeMethod(method: string): string {
	if (method.length === 0) {
		throw new TypeError("Invalid method");
	}
	for (let ii = 0; ii < method.length; ++ii) {
		if (!isHttpTokenCode(StringCharCodeAt(method, ii))) {
			throw new TypeError("Invalid method");
		}
	}
	const upper = StringToUpperCase(method);
	switch (upper) {
		// https://fetch.spec.whatwg.org/#forbidden-method
		case "CONNECT":
		case "TRACE":
		case "TRACK":
			throw new TypeError("Forbidden method");
		case "DELETE":
		case "GET":
		case "HEAD":
		case "OPTIONS":
		case "POST":
		case "PUT":
			return upper;
		default:
			return method;
	}
}

// Private state accessors, assigned from within the class body
/** @internal */ export let getRequestInternal: (request: Request) => RequestInternal;
/** @internal */ export let isRequest: (value: unknown) => value is Request;

export class Request {
	readonly #internal: RequestInternal;
	readonly #headers: Headers;

	static {
		defineInterface(this);
		getRequestInternal = request => request.#internal;
		isRequest = (value: unknown): value is Request => {
			try {
				// @ts-expect-error
				return #internal in value;
			} catch {
				return false;
			}
		};
	}

	// https://fetch.spec.whatwg.org/#dom-request
	/** There is no base URL, so a URL given as `input` is absolute. */
	constructor(input: RequestInfo | URL, init?: RequestInit);
	/** @internal */
	constructor(internal: InternalParameter<RequestInternal>);
	constructor(input: unknown, init: unknown = kEmptyObject) {
		const unwrapped = InternalParameter.unwrap<RequestInternal>(input);
		if (unwrapped !== undefined) {
			this.#internal = unwrapped;
			this.#headers = new Headers(new InternalParameter(unwrapped.headers));
			return;
		}
		requireArguments(arguments.length, 1);
		const inputRequest = isRequest(input) ? getRequestInternal(input) : undefined;
		const inputString = inputRequest === undefined ? StringToWellFormed(`${input}`) : "";
		const options = convertRequestInit(init);

		// The request which this one starts as
		let href: string;
		if (inputRequest === undefined) {
			const record = parse(inputString);
			if (record === undefined) {
				throw new TypeError("Invalid URL");
			} else if (record.protocolEnd + 2 < record.usernameEnd || record.usernameEnd + 1 < record.hostStart) {
				throw new TypeError("Request URL includes credentials");
			}
			href = record.href ?? inputString;
		} else {
			href = inputRequest.url;
		}
		let method = inputRequest?.method ?? "GET";
		let cache = inputRequest?.cache ?? "default";
		let credentials = inputRequest?.credentials ?? "same-origin";
		let integrity = inputRequest?.integrity ?? "";
		let keepalive = inputRequest?.keepalive ?? false;
		let mode = inputRequest?.mode ?? "cors";
		let redirect = inputRequest?.redirect ?? "follow";
		let referrer = inputRequest?.referrer ?? "client";
		let referrerPolicy = inputRequest?.referrerPolicy ?? "";
		let signal: AbortSignal | null | undefined = inputRequest?.signal;

		// What `init` changes
		if (options.window != null) {
			throw new TypeError("'window' must be null");
		}
		const hasInit = !isInitEmpty(options);
		if (hasInit) {
			referrer = "client";
			referrerPolicy = "";
		}
		if (options.referrer !== undefined) {
			if (options.referrer === "") {
				referrer = "no-referrer";
			} else if (parse(options.referrer) === undefined) {
				throw new TypeError("Invalid referrer URL");
			}
		}
		referrerPolicy = options.referrerPolicy ?? referrerPolicy;
		if (options.mode === "navigate") {
			throw new TypeError("Invalid mode");
		}
		mode = options.mode ?? mode;
		credentials = options.credentials ?? credentials;
		cache = options.cache ?? cache;
		if (cache === "only-if-cached" && mode !== "same-origin") {
			throw new TypeError("'only-if-cached' is for the mode 'same-origin'");
		}
		redirect = options.redirect ?? redirect;
		integrity = options.integrity ?? integrity;
		keepalive = options.keepalive ?? keepalive;
		if (options.method !== undefined) {
			method = normalizeMethod(options.method);
		}
		if (options.signal !== undefined) {
			({ signal } = options);
		}
		if (mode === "no-cors" && method !== "GET" && method !== "HEAD" && method !== "POST") {
			throw new TypeError("Method is not allowed with the mode 'no-cors'");
		}
		const headers = options.headers === undefined && inputRequest !== undefined ? cloneHeadersInternal(inputRequest.headers) : createHeadersInternal();
		if (options.headers !== undefined) {
			fillHeaders(headers, options.headers);
		}

		// The body, which is either given or comes from the request given
		const inputBody = inputRequest === undefined ? null : inputRequest.body;
		if ((options.body != null || inputBody !== null) && (method === "GET" || method === "HEAD")) {
			throw new TypeError("Request with this method can't have a body");
		}
		let body = inputBody;
		if (options.body != null) {
			// TODO: Browser semantics throw a `TypeError` here for a stream body with `keepalive`, as
			// they do for forbidden request headers like `Cookie` and `Host`, which are also allowed.
			// These want to be selectable: browser semantics, or the extended ones of a server runtime.
			const extracted = extractBody(options.body);
			({ body } = extracted);
			if (extracted.type !== undefined && getHeader(headers, "content-type") === null) {
				appendHeader(headers, "Content-Type", extracted.type);
			}
		}
		if (body !== null && body.source === undefined) {
			if (options.body != null && options.duplex === undefined) {
				throw new TypeError("Request with a stream body needs 'duplex'");
			} else if (mode !== "same-origin" && mode !== "cors") {
				throw new TypeError("Request with a stream body can't have this mode");
			}
		}
		if (options.body == null && inputBody !== null) {
			if (isBodyUnusable(inputBody)) {
				throw new TypeError("Body is unusable");
			}
			// Nothing throws after this, which takes the body from the request given
			body = proxyBody(inputBody);
		}
		this.#internal = {
			method,
			url: href,
			headers,
			body,
			cache,
			credentials,
			integrity,
			keepalive,
			mode,
			redirect,
			referrer,
			referrerPolicy,
			signal: createDependentAbortSignal(signal == null ? [] : [ signal ]),
		};
		this.#headers = new Headers(new InternalParameter(headers));
	}

	get method(): string { return this.#internal.method; }
	get url(): string { return this.#internal.url; }
	get headers(): Headers { return this.#headers; }

	get destination(): string {
		// eslint-disable-next-line @typescript-eslint/no-unused-expressions
		this.#internal;
		return "";
	}

	get referrer(): string { return this.#internal.referrer === "client" ? "about:client" : ""; }
	get referrerPolicy(): ReferrerPolicy { return this.#internal.referrerPolicy; }
	get mode(): RequestMode { return this.#internal.mode; }
	get credentials(): RequestCredentials { return this.#internal.credentials; }
	get cache(): RequestCache { return this.#internal.cache; }
	get redirect(): RequestRedirect { return this.#internal.redirect; }
	get integrity(): string { return this.#internal.integrity; }
	get keepalive(): boolean { return this.#internal.keepalive; }

	get isReloadNavigation(): boolean {
		// eslint-disable-next-line @typescript-eslint/no-unused-expressions
		this.#internal;
		return false;
	}

	get isHistoryNavigation(): boolean {
		// eslint-disable-next-line @typescript-eslint/no-unused-expressions
		this.#internal;
		return false;
	}

	get signal(): AbortSignal { return this.#internal.signal; }

	get duplex(): RequestDuplex {
		// eslint-disable-next-line @typescript-eslint/no-unused-expressions
		this.#internal;
		return "half";
	}

	// https://fetch.spec.whatwg.org/#body-mixin
	get body(): ReadableStream | null {
		const { body } = this.#internal;
		return body === null ? null : body.stream;
	}

	get bodyUsed(): boolean { return isBodyUsed(this.#internal.body); }

	// https://fetch.spec.whatwg.org/#dom-request-clone
	clone(): Request {
		const internal = this.#internal;
		if (isBodyUnusable(internal.body)) {
			throw new TypeError("Body is unusable");
		}
		return new Request(new InternalParameter<RequestInternal>({
			method: internal.method,
			url: internal.url,
			headers: cloneHeadersInternal(internal.headers),
			body: internal.body === null ? null : cloneBody(internal.body),
			cache: internal.cache,
			credentials: internal.credentials,
			integrity: internal.integrity,
			keepalive: internal.keepalive,
			mode: internal.mode,
			redirect: internal.redirect,
			referrer: internal.referrer,
			referrerPolicy: internal.referrerPolicy,
			signal: createDependentAbortSignal([ internal.signal ]),
		}));
	}

	// https://fetch.spec.whatwg.org/#body-mixin
	arrayBuffer(): Promise<ArrayBuffer> { return promiseTry(() => consumeArrayBuffer(this.#internal)); }
	blob(): Promise<Blob> { return promiseTry(() => consumeBlob(this.#internal)); }
	bytes(): Promise<Uint8Array<ArrayBuffer>> { return promiseTry(() => consumeBytes(this.#internal)); }
	formData(): Promise<FormData> { return promiseTry(() => consumeFormData(this.#internal)); }
	json(): Promise<unknown> { return promiseTry(() => consumeJson(this.#internal)); }
	text(): Promise<string> { return promiseTry(() => consumeText(this.#internal)); }
	textStream(): ReadableStream { return consumeTextStream(this.#internal); }
}

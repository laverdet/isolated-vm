/* eslint-disable @typescript-eslint/restrict-template-expressions */
// https://fetch.spec.whatwg.org/#response-class
import type { BodyInit, BodyInternal, BodyOwner } from "./body.js";
import type { HeadersInternal } from "./headers.js";
import type { Blob } from "@isolated-vm/runtime/fileapi";
import type { ReadableStream } from "@isolated-vm/runtime/streams";
import type { FormData } from "@isolated-vm/runtime/xhr";
import { JSONStringify, RangeError, StringCharCodeAt, StringToWellFormed, TypeError, kEmptyObject } from "@isolated-vm/intrinsics";
import { promiseTry } from "@isolated-vm/runtime/streams/utility";
import { InternalParameter, assertDictionary, coerceByteString, coerceUnsignedShort, defineInterface, requireArguments } from "@isolated-vm/runtime/webidl";
import { url } from "isolated-vm:runtime";
import { cloneBody, consumeArrayBuffer, consumeBlob, consumeBytes, consumeFormData, consumeJson, consumeText, consumeTextStream, convertBodyInit, extractBody, isBodyUnusable, isBodyUsed } from "./body.js";
import { Headers, appendHeader, cloneHeadersInternal, convertHeadersInit, createHeadersInternal, fillHeaders, getHeader } from "./headers.js";

const { parse } = url;

// https://fetch.spec.whatwg.org/#responsetype
export type ResponseType = "basic" | "cors" | "default" | "error" | "opaque" | "opaqueredirect";

// https://fetch.spec.whatwg.org/#responseinit
export interface ResponseInit {
	headers?: Iterable<readonly [ string, string ]> | Record<string, string>;
	status?: number;
	statusText?: string;
}

/**
 * State of a `Response`.
 * @internal
 */
// https://fetch.spec.whatwg.org/#concept-response
export interface ResponseInternal extends BodyOwner {
	type: ResponseType;
	/** Without its fragment, or `undefined` for a response which wasn't fetched */
	url: string | undefined;
	redirected: boolean;
	status: number;
	statusText: string;
}

/** A converted `ResponseInit`, whose `headers` are a list from `convertHeadersInit`. */
interface ConvertedResponseInit {
	headers: string[] | undefined;
	status: number;
	statusText: string;
}

interface ExtractedBody {
	body: BodyInternal;
	type: string | undefined;
}

// https://webidl.spec.whatwg.org/#es-dictionary
function convertResponseInit(init: unknown): ConvertedResponseInit {
	assertDictionary(init);
	const { headers, status, statusText } = init ?? kEmptyObject;
	return {
		headers: headers === undefined ? undefined : convertHeadersInit(headers),
		status: status === undefined ? 200 : coerceUnsignedShort(status),
		statusText: statusText === undefined ? "" : coerceByteString(statusText),
	};
}

// https://httpwg.org/specs/rfc9112.html#status.line
function isReasonPhrase(statusText: string): boolean {
	for (let ii = 0; ii < statusText.length; ++ii) {
		const code = StringCharCodeAt(statusText, ii);
		if (code !== 0x09 && (code < 0x20 || code === 0x7f)) {
			return false;
		}
	}
	return true;
}

// https://fetch.spec.whatwg.org/#null-body-status
function isNullBodyStatus(status: number): boolean {
	return status === 101 || status === 103 || status === 204 || status === 205 || status === 304;
}

function createResponseInternal(type: ResponseType, status: number): ResponseInternal {
	return { type, url: undefined, redirected: false, status, statusText: "", headers: createHeadersInternal(), body: null };
}

// https://fetch.spec.whatwg.org/#initialize-a-response
function initializeResponse(init: ConvertedResponseInit, extracted: ExtractedBody | undefined): ResponseInternal {
	if (init.status < 200 || init.status > 599) {
		throw new RangeError("Status is not in the range 200 to 599");
	} else if (!isReasonPhrase(init.statusText)) {
		throw new TypeError("Invalid status text");
	}
	const internal = createResponseInternal("default", init.status);
	internal.statusText = init.statusText;
	if (init.headers !== undefined) {
		fillHeaders(internal.headers, init.headers);
	}
	if (extracted !== undefined) {
		if (isNullBodyStatus(init.status)) {
			throw new TypeError("Response with this status can't have a body");
		}
		internal.body = extracted.body;
		if (extracted.type !== undefined && getHeader(internal.headers, "content-type") === null) {
			appendHeader(internal.headers, "Content-Type", extracted.type);
		}
	}
	return internal;
}

// Private state accessors, assigned from within the class body
/** @internal */ export let getResponseInternal: (response: Response) => ResponseInternal;
/** @internal */ export let isResponse: (value: unknown) => value is Response;

export class Response {
	readonly #internal: ResponseInternal;
	readonly #headers: Headers;

	static {
		defineInterface(this);
		getResponseInternal = response => response.#internal;
		isResponse = (value: unknown): value is Response => {
			try {
				// @ts-expect-error
				return #internal in value;
			} catch {
				return false;
			}
		};
	}

	// https://fetch.spec.whatwg.org/#dom-response
	constructor(body?: BodyInit | null, init?: ResponseInit);
	/** @internal */
	constructor(internal: InternalParameter<ResponseInternal>);
	constructor(body: unknown = null, init: unknown = kEmptyObject) {
		let internal = InternalParameter.unwrap<ResponseInternal>(body);
		if (internal === undefined) {
			const bodyInit = body === null ? null : convertBodyInit(body);
			const responseInit = convertResponseInit(init);
			internal = initializeResponse(responseInit, bodyInit === null ? undefined : extractBody(bodyInit));
		}
		this.#internal = internal;
		this.#headers = new Headers(new InternalParameter(internal.headers));
	}

	// https://fetch.spec.whatwg.org/#dom-response-error
	static error(): Response {
		const internal = createResponseInternal("error", 0);
		internal.headers.immutable = true;
		return new Response(new InternalParameter(internal));
	}

	// https://fetch.spec.whatwg.org/#dom-response-redirect
	/** There is no base URL, so `url` is absolute. */
	static redirect(url: string | URL, status?: number): Response;
	static redirect(url: unknown, status: unknown = 302): Response {
		requireArguments(arguments.length, 1);
		const input = StringToWellFormed(`${url}`);
		const statusNumber = coerceUnsignedShort(status);
		const record = parse(input);
		if (record === undefined) {
			throw new TypeError("Invalid URL");
		} else if (statusNumber !== 301 && statusNumber !== 302 && statusNumber !== 303 && statusNumber !== 307 && statusNumber !== 308) {
			throw new RangeError("Status is not a redirect status");
		}
		const internal = createResponseInternal("default", statusNumber);
		appendHeader(internal.headers, "Location", record.href ?? input);
		internal.headers.immutable = true;
		return new Response(new InternalParameter(internal));
	}

	// https://fetch.spec.whatwg.org/#dom-response-json
	static json(data: unknown, init?: ResponseInit): Response;
	static json(data: unknown, init: unknown = kEmptyObject): Response {
		requireArguments(arguments.length, 1);
		const responseInit = convertResponseInit(init);
		const text = JSONStringify(data) as string | undefined;
		if (text === undefined) {
			throw new TypeError("Value is not JSON serializable");
		}
		const internal = initializeResponse(responseInit, { body: extractBody(text).body, type: "application/json" });
		return new Response(new InternalParameter(internal));
	}

	get type(): ResponseType { return this.#internal.type; }
	get url(): string { return this.#internal.url ?? ""; }
	get redirected(): boolean { return this.#internal.redirected; }
	get status(): number { return this.#internal.status; }

	// https://fetch.spec.whatwg.org/#ok-status
	get ok(): boolean {
		const { status } = this.#internal;
		return status >= 200 && status <= 299;
	}

	get statusText(): string { return this.#internal.statusText; }
	get headers(): Headers { return this.#headers; }

	// https://fetch.spec.whatwg.org/#body-mixin
	get body(): ReadableStream | null {
		const { body } = this.#internal;
		return body === null ? null : body.stream;
	}

	get bodyUsed(): boolean { return isBodyUsed(this.#internal.body); }

	// https://fetch.spec.whatwg.org/#dom-response-clone
	clone(): Response {
		const internal = this.#internal;
		if (isBodyUnusable(internal.body)) {
			throw new TypeError("Body is unusable");
		}
		const headers: HeadersInternal = cloneHeadersInternal(internal.headers);
		headers.immutable = internal.headers.immutable;
		return new Response(new InternalParameter<ResponseInternal>({
			type: internal.type,
			url: internal.url,
			redirected: internal.redirected,
			status: internal.status,
			statusText: internal.statusText,
			headers,
			body: internal.body === null ? null : cloneBody(internal.body),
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

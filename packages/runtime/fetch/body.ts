/* eslint-disable @typescript-eslint/restrict-template-expressions */
/* eslint-disable @typescript-eslint/prefer-for-of */
// https://fetch.spec.whatwg.org/#bodies
import type { HeadersInternal } from "./headers.js";
import type { BlobInternal } from "@isolated-vm/runtime/fileapi/blob";
import type { MimeType } from "@isolated-vm/runtime/mimesniff";
import type { ReadableStream } from "@isolated-vm/runtime/streams";
import type { URLSearchParams } from "@isolated-vm/runtime/url";
import { ArrayBufferIsView, ArrayPush, ArraySlice, JSONParse, PromiseWithResolvers, StringCharCodeAt, StringSlice, StringToWellFormed, TypeError, TypedArrayBuffer, TypedArrayByteLength, TypedArraySet, TypedArrayToStringTag, Uint8Array } from "@isolated-vm/intrinsics";
import { utf8Decode, utf8DecodeWithoutBOM, utf8Encode } from "@isolated-vm/runtime/encoding/utf8";
import { Blob, createBlobInternalFromBytes, createBlobStream, getBlobInternal, isBlob } from "@isolated-vm/runtime/fileapi/blob";
import { mimeTypeEssence, mimeTypeParameter, parseMimeType, serializeMimeType } from "@isolated-vm/runtime/mimesniff";
import { createReadableStream, getReadableStreamInternal, isReadableStream } from "@isolated-vm/runtime/streams/readable";
import { isURLSearchParams, parseFormUrlencoded, serializeURLSearchParams } from "@isolated-vm/runtime/url/search-params";
import { InternalParameter, copyBufferSource, isArrayBuffer } from "@isolated-vm/runtime/webidl";
import { FormData, getFormDataEntryList, isFormData } from "@isolated-vm/runtime/xhr/form-data";
import { StringReader } from "isolated-vm:runtime";
import { getHeader } from "./headers.js";
import { encodeMultipartFormData, parseMultipartFormData } from "./multipart.js";

const kTab = 0x09;
const kSpace = 0x20;
const kQuote = 0x22;
const kComma = 0x2c;
const kBackslash = 0x5c;

const kEmptyBytes = new Uint8Array(0);

// https://fetch.spec.whatwg.org/#bodyinit-unions
export type BodyInit =
	ArrayBuffer | ArrayBufferView<ArrayBuffer> | Blob | FormData | ReadableStream | URLSearchParams | string;

/**
 * The body of a request or response.
 * @internal
 */
// https://fetch.spec.whatwg.org/#concept-body
export interface BodyInternal {
	/** Replaced when the body is cloned */
	stream: ReadableStream;
	/**
	 * What `stream` was made from, unless it was given as a stream. These are the same bytes for as
	 * long as the stream is not disturbed.
	 */
	readonly source: BlobInternal | Uint8Array | undefined;
}

/**
 * What the methods of the `Body` mixin need of the request or response they are on.
 * @internal
 */
export interface BodyOwner {
	body: BodyInternal | null;
	readonly headers: HeadersInternal;
}

// https://webidl.spec.whatwg.org/#es-union
/**
 * Converts a `BodyInit`. A string is converted here, and everything else is left as it is, for
 * `extractBody` to read.
 * @internal
 */
export function convertBodyInit(value: unknown): BodyInit {
	if (isReadableStream(value) || isBlob(value) || ArrayBufferIsView(value) || isArrayBuffer(value) || isFormData(value) || isURLSearchParams(value)) {
		return value as BodyInit;
	}
	return StringToWellFormed(`${value}`);
}

/** A stream of `bytes` in one chunk. */
function createBytesStream(bytes: Uint8Array): ReadableStream {
	// eslint-disable-next-line @typescript-eslint/require-await
	const stream = createReadableStream(() => undefined, async () => {
		const { controller } = getReadableStreamInternal(stream);
		if (TypedArrayByteLength(bytes) !== 0) {
			controller.enqueue(bytes);
		}
		controller.close();
	}, async () => {}, 0);
	return stream;
}

// https://fetch.spec.whatwg.org/#concept-bodyinit-extract
/**
 * Makes a body from a converted `BodyInit`, along with the `Content-Type` it implies, if any. The
 * bytes of a buffer source are copied now.
 * @internal
 */
export function extractBody(init: BodyInit): { body: BodyInternal; type: string | undefined } {
	if (typeof init === "string") {
		const bytes = utf8Encode(init);
		return { body: { stream: createBytesStream(bytes), source: bytes }, type: "text/plain;charset=UTF-8" };
	} else if (isReadableStream(init)) {
		const stream = getReadableStreamInternal(init);
		if (stream.disturbed || stream.reader !== undefined) {
			throw new TypeError("Body stream is disturbed or locked");
		}
		return { body: { stream: init, source: undefined }, type: undefined };
	} else if (isBlob(init)) {
		const source = getBlobInternal(init);
		return { body: { stream: createBlobStream(source), source }, type: source.type === "" ? undefined : source.type };
	} else if (isFormData(init)) {
		const source = encodeMultipartFormData(getFormDataEntryList(init));
		return { body: { stream: createBlobStream(source), source }, type: source.type };
	} else if (isURLSearchParams(init)) {
		const bytes = utf8Encode(serializeURLSearchParams(init));
		return { body: { stream: createBytesStream(bytes), source: bytes }, type: "application/x-www-form-urlencoded;charset=UTF-8" };
	} else {
		const bytes = copyBufferSource(init);
		return { body: { stream: createBytesStream(bytes), source: bytes }, type: undefined };
	}
}

// https://fetch.spec.whatwg.org/#body-unusable
/** @internal */
export function isBodyUnusable(body: BodyInternal | null): boolean {
	if (body === null) {
		return false;
	}
	const stream = getReadableStreamInternal(body.stream);
	return stream.disturbed || stream.reader !== undefined;
}

// https://fetch.spec.whatwg.org/#dom-body-bodyused
/** @internal */
export function isBodyUsed(body: BodyInternal | null): boolean {
	return body !== null && getReadableStreamInternal(body.stream).disturbed;
}

// https://fetch.spec.whatwg.org/#concept-body-clone
/**
 * Tees `body`, which keeps one branch, and returns a body of the other.
 * @internal
 */
export function cloneBody(body: BodyInternal): BodyInternal {
	// The chunks of a body are `Uint8Array`, which each branch gets its own copy of. Anything else is
	// an error to whoever consumes it, and is the same object in both.
	const branches = getReadableStreamInternal(body.stream).tee(chunk => {
		try {
			return TypedArrayToStringTag(chunk) === "Uint8Array" ? new Uint8Array(chunk as Uint8Array) : chunk;
		} catch {
			// Its buffer is detached
			return chunk;
		}
	});
	body.stream = branches[0]!;
	return { stream: branches[1]!, source: body.source };
}

// https://streams.spec.whatwg.org/#readablestream-create-a-proxy
/**
 * A body which reads from `body`, whose stream is locked and disturbed from here on.
 * @internal
 */
export function proxyBody(body: BodyInternal): BodyInternal {
	const source = getReadableStreamInternal(body.stream);
	const reader = source.acquireDefaultReader();
	source.disturbed = true;
	const stream = createReadableStream(() => undefined, async () => {
		const { promise, resolve } = PromiseWithResolvers<undefined>();
		const { controller } = getReadableStreamInternal(stream);
		reader.read({
			chunk: chunk => {
				if (controller.canCloseOrEnqueue) {
					controller.enqueue(chunk);
				}
				resolve(undefined);
			},
			close: () => {
				if (controller.canCloseOrEnqueue) {
					controller.close();
				}
				resolve(undefined);
			},
			error: error => {
				controller.error(error);
				resolve(undefined);
			},
		});
		return promise;
	}, async reason => source.cancel(reason), 0);
	return { stream, source: body.source };
}

// https://fetch.spec.whatwg.org/#header-value-get-decode-and-split
/** The values of a header, split on the commas which aren't in quotes. */
function splitHeaderValues(value: string): string[] {
	const values: string[] = [];
	for (let position = 0; ;) {
		const start = position;
		while (position < value.length && StringCharCodeAt(value, position) !== kComma) {
			// https://fetch.spec.whatwg.org/#collect-an-http-quoted-string
			if (StringCharCodeAt(value, position++) === kQuote) {
				while (position < value.length) {
					const code = StringCharCodeAt(value, position++);
					if (code === kBackslash) {
						++position;
					} else if (code === kQuote) {
						break;
					}
				}
			}
		}
		let first = start;
		let last = position < value.length ? position : value.length;
		while (first < last && (StringCharCodeAt(value, first) === kSpace || StringCharCodeAt(value, first) === kTab)) {
			++first;
		}
		while (last > first && (StringCharCodeAt(value, last - 1) === kSpace || StringCharCodeAt(value, last - 1) === kTab)) {
			--last;
		}
		ArrayPush(values, StringSlice(value, first, last));
		if (position >= value.length) {
			return values;
		}
		++position;
	}
}

// https://fetch.spec.whatwg.org/#concept-header-extract-mime-type
/**
 * The MIME type which the `Content-Type` headers of a header list come to, or `undefined`.
 * @internal
 */
export function extractMimeType(headers: HeadersInternal): MimeType | undefined {
	const value = getHeader(headers, "content-type");
	if (value === null) {
		return;
	}
	const values = splitHeaderValues(value);
	let charset: string | undefined;
	let essence: string | undefined;
	let mimeType: MimeType | undefined;
	for (let ii = 0; ii < values.length; ++ii) {
		const next = parseMimeType(values[ii]!);
		if (next === undefined || mimeTypeEssence(next) === "*/*") {
			continue;
		}
		mimeType = next;
		const nextCharset = mimeTypeParameter(next, "charset");
		if (mimeTypeEssence(next) !== essence) {
			charset = nextCharset;
			essence = mimeTypeEssence(next);
		} else if (nextCharset === undefined && charset !== undefined) {
			// A type which repeats the one before it keeps that one's `charset`
			const parameters = ArraySlice(next.parameters);
			ArrayPush(parameters, "charset", charset);
			mimeType = { type: next.type, subtype: next.subtype, parameters };
		}
	}
	return mimeType;
}

/** Reads a body a chunk at a time. */
interface ChunkReader {
	/** What the last `next()` read */
	chunk: Uint8Array | undefined;
	/** Reads a chunk, and resolves to whether there was one. It rejects for one which isn't bytes. */
	next: () => Promise<boolean>;
}

/**
 * Locks and disturbs the stream of `body`. No promise in here is resolved with a chunk, which would
 * look for a `then` on it that `Object.prototype` may have been given.
 */
function makeChunkReader(body: BodyInternal): ChunkReader {
	const stream = getReadableStreamInternal(body.stream);
	const reader = stream.acquireDefaultReader();
	stream.disturbed = true;
	let settled: PromiseWithResolvers<boolean>;
	const readRequest = {
		chunk: (chunk: unknown) => {
			if (TypedArrayToStringTag(chunk) === "Uint8Array") {
				chunkReader.chunk = chunk as Uint8Array;
				settled.resolve(true);
			} else {
				settled.reject(new TypeError("Body chunk is not a 'Uint8Array'"));
			}
		},
		close: () => settled.resolve(false),
		error: (error: unknown) => settled.reject(error),
	};
	const chunkReader: ChunkReader = {
		chunk: undefined,
		next: () => {
			settled = PromiseWithResolvers();
			reader.read(readRequest);
			return settled.promise;
		},
	};
	return chunkReader;
}

// https://fetch.spec.whatwg.org/#dom-body-textstream
/**
 * The body of `owner` decoded as UTF-8, whatever its headers say.
 * @internal
 */
export function consumeTextStream(owner: BodyOwner): ReadableStream {
	const { body } = owner;
	if (isBodyUnusable(body)) {
		throw new TypeError("Body is unusable");
	}
	const reader = body === null ? undefined : makeChunkReader(body);
	const decoder = new StringReader("utf-8", false, false);
	const stream = createReadableStream(() => undefined, async () => {
		// A pull has to enqueue or close, and a chunk which ends inside a character decodes to nothing
		while (true) {
			const more = reader !== undefined && await reader.next();
			const text = decoder.read(more ? reader.chunk! : kEmptyBytes, !more) ?? "";
			const { controller } = getReadableStreamInternal(stream);
			if (!controller.canCloseOrEnqueue) {
				return;
			}
			if (text !== "") {
				controller.enqueue(text);
			}
			if (!more) {
				controller.close();
			}
			if (text !== "" || !more) {
				return;
			}
		}
	}, async reason => {
		if (body !== null) {
			await getReadableStreamInternal(body.stream).cancel(reason);
		}
	}, 0);
	return stream;
}

// https://fetch.spec.whatwg.org/#concept-body-consume-body
/**
 * Reads every byte of the body of `owner`, and returns what `convert` makes of them. No promise in
 * here is resolved with an object, which would look for a `then` on it that `Object.prototype` may
 * have been given.
 */
async function consumeBody<Type>(owner: BodyOwner, convert: (bytes: Uint8Array<ArrayBuffer>, headers: HeadersInternal) => Type): Promise<Type> {
	const { body } = owner;
	if (isBodyUnusable(body)) {
		throw new TypeError("Body is unusable");
	}
	const chunks: Uint8Array[] = [];
	if (body !== null) {
		// https://streams.spec.whatwg.org/#readablestreamdefaultreader-read-all-bytes
		const reader = makeChunkReader(body);
		while (await reader.next()) {
			ArrayPush(chunks, reader.chunk!);
		}
	}
	// The chunks are measured now, since whoever enqueued one may have resized or detached it since
	let size = 0;
	for (let ii = 0; ii < chunks.length; ++ii) {
		size += TypedArrayByteLength(chunks[ii]!);
	}
	const bytes = new Uint8Array(size);
	for (let ii = 0, offset = 0; ii < chunks.length; ++ii) {
		const chunk = chunks[ii]!;
		TypedArraySet(bytes, chunk, offset);
		offset += TypedArrayByteLength(chunk);
	}
	return convert(bytes, owner.headers);
}

// https://fetch.spec.whatwg.org/#dom-body-arraybuffer
/** @internal */
export function consumeArrayBuffer(owner: BodyOwner): Promise<ArrayBuffer> {
	return consumeBody(owner, bytes => TypedArrayBuffer(bytes) as ArrayBuffer);
}

// https://fetch.spec.whatwg.org/#dom-body-blob
/** @internal */
export function consumeBlob(owner: BodyOwner): Promise<Blob> {
	return consumeBody(owner, (bytes, headers) => {
		const mimeType = extractMimeType(headers);
		return new Blob(new InternalParameter(createBlobInternalFromBytes(bytes, mimeType === undefined ? "" : serializeMimeType(mimeType))));
	});
}

// https://fetch.spec.whatwg.org/#dom-body-bytes
/** @internal */
export function consumeBytes(owner: BodyOwner): Promise<Uint8Array<ArrayBuffer>> {
	return consumeBody(owner, bytes => bytes);
}

// https://fetch.spec.whatwg.org/#dom-body-formdata
/** @internal */
export function consumeFormData(owner: BodyOwner): Promise<FormData> {
	return consumeBody(owner, (bytes, headers) => {
		const mimeType = extractMimeType(headers);
		const essence = mimeType === undefined ? "" : mimeTypeEssence(mimeType);
		if (essence === "multipart/form-data") {
			const boundary = mimeTypeParameter(mimeType!, "boundary");
			const list = boundary === undefined ? undefined : parseMultipartFormData(bytes, boundary);
			if (list === undefined) {
				throw new TypeError("Body is not valid 'multipart/form-data'");
			}
			return new FormData(new InternalParameter(list));
		} else if (essence === "application/x-www-form-urlencoded") {
			return new FormData(new InternalParameter(parseFormUrlencoded(utf8DecodeWithoutBOM(bytes))));
		}
		throw new TypeError("Body is not form data");
	});
}

// https://fetch.spec.whatwg.org/#dom-body-json
/** @internal */
export function consumeJson(owner: BodyOwner): Promise<unknown> {
	return consumeBody(owner, bytes => JSONParse(utf8Decode(bytes)) as unknown);
}

// https://fetch.spec.whatwg.org/#dom-body-text
/** @internal */
export function consumeText(owner: BodyOwner): Promise<string> {
	return consumeBody(owner, utf8Decode);
}

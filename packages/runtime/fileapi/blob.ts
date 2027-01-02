/* eslint-disable @typescript-eslint/no-base-to-string */
/* eslint-disable @typescript-eslint/restrict-template-expressions */
/* eslint-disable @typescript-eslint/prefer-for-of */
// https://w3c.github.io/FileAPI/#blob-section
import type { ReadableStream } from "@isolated-vm/runtime/streams";
import { ArrayBufferIsView, ArrayPush, MathMax, MathMin, StringCharCodeAt, StringSlice, StringToLowerCase, StringToWellFormed, SymbolIterator, TypeError, TypedArrayBuffer, TypedArrayByteLength, TypedArrayByteOffset, TypedArraySet, Uint8Array, kEmptyObject } from "@isolated-vm/intrinsics";
import { utf8Decode, utf8Encode } from "@isolated-vm/runtime/encoding/utf8";
import { createReadableStream, getReadableStreamInternal } from "@isolated-vm/runtime/streams/readable";
import { InternalParameter, assertDictionary, coerceClampLongLong, coerceEnum, copyBufferSource, defineInterface, defineInternal, isArrayBuffer, iterableFromMethod } from "@isolated-vm/runtime/webidl";
import { StringReader } from "isolated-vm:runtime";

const kLineFeed = 0x0a;
const kCarriageReturn = 0x0d;

// `stream()` hands out the bytes of a segment in chunks of at most this many
const kStreamChunkSize = 0x1_0000;

const kEmptyBytes = new Uint8Array(0);

// https://w3c.github.io/FileAPI/#typedefdef-blobpart
export type BlobPart = ArrayBuffer | ArrayBufferView<ArrayBuffer> | Blob | string;

// https://w3c.github.io/FileAPI/#enumdef-endingtype
const kEndingTypes = [ "transparent", "native" ] as const;
export type EndingType = typeof kEndingTypes[number];

// https://w3c.github.io/FileAPI/#dictdef-blobpropertybag
export interface BlobPropertyBag {
	endings?: EndingType;
	type?: string;
}

/**
 * A run of the bytes of a blob. Blobs share segments, which never change. Nothing here needs the
 * bytes to be in the agent: `size` and `slice` are arithmetic, and the read is asynchronous.
 * @internal
 */
export interface BlobSegment {
	/** Length in bytes, which is not zero */
	readonly size: number;
	/** The segment of the bytes in `[ start, end )`, which is not empty */
	slice: (start: number, end: number) => BlobSegment;
	/** Copies the bytes into `target`, which is `size` long */
	read: (target: Uint8Array) => Promise<void>;
}

/**
 * State of a `Blob`.
 * @internal
 */
export interface BlobInternal {
	readonly segments: readonly BlobSegment[];
	readonly size: number;
	readonly type: string;
}

/** Bytes held in the agent. The view is private to the segment, so nothing can change them. */
class BytesSegment implements BlobSegment {
	readonly size: number;
	readonly #bytes: Uint8Array;

	static { defineInternal(this); }

	constructor(bytes: Uint8Array) {
		this.#bytes = bytes;
		this.size = TypedArrayByteLength(bytes);
	}

	slice(start: number, end: number): BlobSegment {
		const bytes = this.#bytes;
		return new BytesSegment(new Uint8Array(TypedArrayBuffer(bytes), TypedArrayByteOffset(bytes) + start, end - start));
	}

	// eslint-disable-next-line @typescript-eslint/require-await
	async read(target: Uint8Array): Promise<void> {
		TypedArraySet(target, this.#bytes);
	}
}

// Private state accessors, assigned from within the class body
/** @internal */ export let getBlobInternal: (blob: Blob) => BlobInternal;
/** @internal */ export let isBlob: (value: unknown) => value is Blob;

// https://w3c.github.io/FileAPI/#convert-line-endings-to-native
/** The native line ending is a line feed. */
function convertLineEndingsToNative(string: string): string {
	let result = "";
	let start = 0;
	for (let ii = 0; ii < string.length; ++ii) {
		if (StringCharCodeAt(string, ii) === kCarriageReturn) {
			result += `${StringSlice(string, start, ii)}\n`;
			if (StringCharCodeAt(string, ii + 1) === kLineFeed) {
				++ii;
			}
			start = ii + 1;
		}
	}
	return start === 0 ? string : result + StringSlice(string, start);
}

// https://w3c.github.io/FileAPI/#dfn-type
/** Lowercase, or empty for anything but printable ASCII. */
function normalizeType(type: string): string {
	for (let ii = 0; ii < type.length; ++ii) {
		const code = StringCharCodeAt(type, ii);
		if (code < 0x20 || code > 0x7e) {
			return "";
		}
	}
	return StringToLowerCase(type);
}

// https://webidl.spec.whatwg.org/#es-sequence
/**
 * Converts a `sequence<BlobPart>`. Strings are converted here, and the buffer sources and blobs are
 * left as they are, for `createBlobInternal` to read.
 * @internal
 */
export function convertBlobParts(blobParts: unknown): unknown[] {
	if ((typeof blobParts !== "object" || blobParts === null) && typeof blobParts !== "function") {
		throw new TypeError("Provided value is not of type 'sequence'");
	}
	const method = (blobParts as Record<symbol, unknown>)[SymbolIterator];
	if (method == null) {
		throw new TypeError("Provided value is not of type 'sequence'");
	}
	const parts: unknown[] = [];
	for (const part of iterableFromMethod(blobParts, method)) {
		if (ArrayBufferIsView(part) || isArrayBuffer(part) || isBlob(part)) {
			ArrayPush(parts, part);
		} else {
			ArrayPush(parts, StringToWellFormed(`${part}`));
		}
	}
	return parts;
}

// https://webidl.spec.whatwg.org/#es-dictionary
/**
 * Converts a `BlobPropertyBag`, whose members are read in lexicographical order.
 * @internal
 */
export function convertBlobPropertyBag(options: unknown): Required<BlobPropertyBag> {
	assertDictionary(options);
	const { endings, type } = options ?? kEmptyObject;
	return {
		endings: endings === undefined ? "transparent" : coerceEnum(endings, kEndingTypes),
		type: type === undefined ? "" : normalizeType(`${type}`),
	};
}

// https://w3c.github.io/FileAPI/#process-blob-parts
/**
 * Makes the state of a blob from converted parts and options. The bytes of buffer sources are copied
 * now.
 * @internal
 */
export function createBlobInternal(parts: readonly unknown[], options: Required<BlobPropertyBag>): BlobInternal {
	const segments: BlobSegment[] = [];
	let size = 0;
	for (let ii = 0; ii < parts.length; ++ii) {
		const part = parts[ii];
		if (isBlob(part)) {
			const internal = getBlobInternal(part);
			for (let jj = 0; jj < internal.segments.length; ++jj) {
				ArrayPush(segments, internal.segments[jj]!);
			}
			size += internal.size;
		} else {
			const segment = new BytesSegment(
				typeof part === "string"
					? utf8Encode(options.endings === "native" ? convertLineEndingsToNative(part) : part)
					: copyBufferSource(part as ArrayBuffer | ArrayBufferView));
			if (segment.size !== 0) {
				ArrayPush(segments, segment);
				size += segment.size;
			}
		}
	}
	return { segments, size, type: options.type };
}

/**
 * Makes the state of a blob over `bytes`, which are not copied and must not change afterwards.
 * @internal
 */
export function createBlobInternalFromBytes(bytes: Uint8Array, type: string): BlobInternal {
	const size = TypedArrayByteLength(bytes);
	return { segments: size === 0 ? [] : [ new BytesSegment(bytes) ], size, type: normalizeType(type) };
}

/**
 * Every byte of a blob, through `convert`. No promise in here is resolved with the bytes, which would
 * look for a `then` on them that `Object.prototype` may have been given.
 */
async function readBlob<Type>(internal: BlobInternal, convert: (bytes: Uint8Array<ArrayBuffer>) => Type): Promise<Type> {
	const { segments } = internal;
	const bytes = new Uint8Array(internal.size);
	const buffer = TypedArrayBuffer(bytes);
	let offset = 0;
	for (let ii = 0; ii < segments.length; ++ii) {
		const segment = segments[ii]!;
		await segment.read(new Uint8Array(buffer, offset, segment.size));
		offset += segment.size;
	}
	return convert(bytes);
}

/** Reads a blob a chunk at a time. */
interface ChunkReader {
	/** What the last `next()` read, or `undefined` past the end */
	chunk: Uint8Array<ArrayBuffer> | undefined;
	/** Reads a chunk into `chunk`. The promise isn't resolved with it, for the reason `readBlob` gives. */
	next: () => Promise<void>;
}

function makeChunkReader(internal: BlobInternal): ChunkReader {
	const { segments } = internal;
	let index = 0;
	let offset = 0;
	const reader: ChunkReader = {
		chunk: undefined,
		next: async () => {
			reader.chunk = undefined;
			if (index === segments.length) {
				return;
			}
			const segment = segments[index]!;
			const length = MathMin(kStreamChunkSize, segment.size - offset);
			const chunk = new Uint8Array(length);
			await (length === segment.size ? segment : segment.slice(offset, offset + length)).read(chunk);
			offset += length;
			if (offset === segment.size) {
				++index;
				offset = 0;
			}
			reader.chunk = chunk;
		},
	};
	return reader;
}

// https://w3c.github.io/FileAPI/#blob-get-stream
/** @internal */
export function createBlobStream(internal: BlobInternal): ReadableStream {
	const reader = makeChunkReader(internal);
	const stream = createReadableStream(() => undefined, async () => {
		await reader.next();
		const { chunk } = reader;
		// The stream may have been canceled during the read
		const { controller } = getReadableStreamInternal(stream);
		if (controller.canCloseOrEnqueue) {
			if (chunk === undefined) {
				controller.close();
			} else {
				controller.enqueue(chunk);
			}
		}
	}, async () => {}, 0);
	return stream;
}

// https://w3c.github.io/FileAPI/#dfn-slice
/** A position from the end when negative, bounded by the size. */
function relativePosition(position: number, size: number): number {
	return position < 0 ? MathMax(size + position, 0) : MathMin(position, size);
}

export class Blob {
	readonly #internal: BlobInternal;

	static {
		defineInterface(this);
		getBlobInternal = blob => blob.#internal;
		isBlob = (value: unknown): value is Blob => {
			try {
				// @ts-expect-error
				return #internal in value;
			} catch {
				return false;
			}
		};
	}

	// https://w3c.github.io/FileAPI/#dom-blob-blob
	constructor(blobParts?: Iterable<BlobPart>, options?: BlobPropertyBag);
	/** @internal */
	constructor(internal: InternalParameter<BlobInternal>);
	constructor(blobParts: unknown = undefined, options: unknown = undefined) {
		const internal = InternalParameter.unwrap<BlobInternal>(blobParts);
		if (internal === undefined) {
			const parts = blobParts === undefined ? [] : convertBlobParts(blobParts);
			this.#internal = createBlobInternal(parts, convertBlobPropertyBag(options));
		} else {
			this.#internal = internal;
		}
	}

	get size(): number { return this.#internal.size; }
	get type(): string { return this.#internal.type; }

	// https://w3c.github.io/FileAPI/#dfn-slice
	slice(start?: number, end?: number, contentType?: string): Blob;
	slice(start: unknown = undefined, end: unknown = undefined, contentType: unknown = undefined): Blob {
		const { segments, size } = this.#internal;
		const first = start === undefined ? 0 : relativePosition(coerceClampLongLong(start), size);
		const last = end === undefined ? size : relativePosition(coerceClampLongLong(end), size);
		const type = contentType === undefined ? "" : normalizeType(`${contentType}`);
		const sliced: BlobSegment[] = [];
		// `offset` is the position of each segment in the blob
		for (let ii = 0, offset = 0; ii < segments.length && offset < last; ++ii) {
			const segment = segments[ii]!;
			const segmentStart = MathMax(first - offset, 0);
			const segmentEnd = MathMin(last - offset, segment.size);
			if (segmentStart === 0 && segmentEnd === segment.size) {
				ArrayPush(sliced, segment);
			} else if (segmentStart < segmentEnd) {
				ArrayPush(sliced, segment.slice(segmentStart, segmentEnd));
			}
			offset += segment.size;
		}
		return new Blob(new InternalParameter<BlobInternal>({ segments: sliced, size: MathMax(last - first, 0), type }));
	}

	// https://w3c.github.io/FileAPI/#dom-blob-stream
	stream(): ReadableStream {
		return createBlobStream(this.#internal);
	}

	// https://w3c.github.io/FileAPI/#dom-blob-textstream
	/** The bytes decoded as UTF-8, whatever `type` says. */
	textStream(): ReadableStream {
		const reader = makeChunkReader(this.#internal);
		const decoder = new StringReader("utf-8", false, false);
		const stream = createReadableStream(() => undefined, async () => {
			// A pull has to enqueue or close, and a chunk which ends inside a character decodes to nothing
			while (true) {
				await reader.next();
				const { chunk } = reader;
				const text = decoder.read(chunk ?? kEmptyBytes, chunk === undefined) ?? "";
				const { controller } = getReadableStreamInternal(stream);
				if (!controller.canCloseOrEnqueue) {
					return;
				}
				if (text !== "") {
					controller.enqueue(text);
				}
				if (chunk === undefined) {
					controller.close();
				}
				if (text !== "" || chunk === undefined) {
					return;
				}
			}
		}, async () => {}, 0);
		return stream;
	}

	// https://w3c.github.io/FileAPI/#dom-blob-text
	async text(): Promise<string> {
		return readBlob(this.#internal, utf8Decode);
	}

	// https://w3c.github.io/FileAPI/#dom-blob-arraybuffer
	async arrayBuffer(): Promise<ArrayBuffer> {
		return readBlob(this.#internal, bytes => TypedArrayBuffer(bytes) as ArrayBuffer);
	}

	// https://w3c.github.io/FileAPI/#dom-blob-bytes
	async bytes(): Promise<Uint8Array<ArrayBuffer>> {
		return readBlob(this.#internal, bytes => bytes);
	}
}

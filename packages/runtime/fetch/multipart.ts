// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#multipart-form-data
import type { BlobInternal } from "@isolated-vm/runtime/fileapi/blob";
import type { FormDataEntryList } from "@isolated-vm/runtime/xhr/form-data";
import { ArrayPush, DateNow, MathFloor, MathRandom, StringCharCodeAt, StringSlice, TypedArrayBuffer, TypedArrayByteLength, TypedArrayByteOffset, Uint8Array } from "@isolated-vm/intrinsics";
import { utf8DecodeWithoutBOM } from "@isolated-vm/runtime/encoding/utf8";
import { createBlobInternal, createBlobInternalFromBytes, getBlobInternal } from "@isolated-vm/runtime/fileapi/blob";
import { File, getFileInternal } from "@isolated-vm/runtime/fileapi/file";
import { InternalParameter } from "@isolated-vm/runtime/webidl";

const kTab = 0x09;
const kLineFeed = 0x0a;
const kCarriageReturn = 0x0d;
const kSpace = 0x20;
const kQuote = 0x22;
const kPercent = 0x25;
const kDash = 0x2d;
const kColon = 0x3a;

const kBoundaryAlphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
const kBoundaryRandomLength = 24;

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#multipart/form-data-boundary-string
function makeBoundary(): string {
	let boundary = "----FormBoundary";
	for (let ii = 0; ii < kBoundaryRandomLength; ++ii) {
		boundary += kBoundaryAlphabet[MathFloor(MathRandom() * kBoundaryAlphabet.length)]!;
	}
	return boundary;
}

/** Every carriage return and line feed which isn't half of a `\r\n` becomes one. */
function normalizeLineEndings(string: string): string {
	let result = "";
	let start = 0;
	for (let ii = 0; ii < string.length; ++ii) {
		const code = StringCharCodeAt(string, ii);
		if (code === kCarriageReturn && StringCharCodeAt(string, ii + 1) === kLineFeed) {
			++ii;
		} else if (code === kCarriageReturn || code === kLineFeed) {
			result += `${StringSlice(string, start, ii)}\r\n`;
			start = ii + 1;
		}
	}
	return start === 0 ? string : result + StringSlice(string, start);
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#multipart-form-data
/** Escapes a name or a file name, which is between quotes on a line of its own. */
function escapeQuoted(string: string): string {
	let result = "";
	let start = 0;
	for (let ii = 0; ii < string.length; ++ii) {
		const code = StringCharCodeAt(string, ii);
		if (code === kLineFeed || code === kCarriageReturn || code === kQuote) {
			result += `${StringSlice(string, start, ii)}${code === kLineFeed ? "%0A" : code === kCarriageReturn ? "%0D" : "%22"}`;
			start = ii + 1;
		}
	}
	return start === 0 ? string : result + StringSlice(string, start);
}

/** The reverse of `escapeQuoted`. */
function unescapeQuoted(string: string): string {
	let result = "";
	let start = 0;
	for (let ii = 0; ii + 2 < string.length; ++ii) {
		if (StringCharCodeAt(string, ii) === kPercent) {
			const escape = StringSlice(string, ii, ii + 3);
			const unescaped = escape === "%0A" ? "\n" : escape === "%0D" ? "\r" : escape === "%22" ? '"' : undefined;
			if (unescaped !== undefined) {
				result += StringSlice(string, start, ii) + unescaped;
				ii += 2;
				start = ii + 1;
			}
		}
	}
	return start === 0 ? string : result + StringSlice(string, start);
}

// https://html.spec.whatwg.org/multipage/form-control-infrastructure.html#multipart/form-data-encoding-algorithm
/**
 * Encodes an entry list as `multipart/form-data`. The type of the result has the boundary, and the
 * bytes of the files are shared, not copied.
 * @internal
 */
export function encodeMultipartFormData(list: Readonly<FormDataEntryList>): BlobInternal {
	const boundary = makeBoundary();
	const parts: unknown[] = [];
	let text = "";
	for (let ii = 0; ii < list.length; ii += 2) {
		const name = escapeQuoted(normalizeLineEndings(list[ii] as string));
		const value = list[ii + 1]!;
		text += `--${boundary}\r\nContent-Disposition: form-data; name="${name}"`;
		if (typeof value === "string") {
			text += `\r\n\r\n${normalizeLineEndings(value)}\r\n`;
		} else {
			const filename = escapeQuoted(getFileInternal(value).name);
			const { type } = getBlobInternal(value);
			text += `; filename="${filename}"\r\nContent-Type: ${type === "" ? "application/octet-stream" : type}\r\n\r\n`;
			ArrayPush(parts, text, value);
			text = "\r\n";
		}
	}
	ArrayPush(parts, `${text}--${boundary}--\r\n`);
	return createBlobInternal(parts, { endings: "transparent", type: `multipart/form-data; boundary=${boundary}` });
}

/** Whether `pattern` is what `bytes` has at `position`. */
function matches(bytes: Uint8Array, position: number, pattern: Uint8Array): boolean {
	for (let ii = 0; ii < pattern.length; ++ii) {
		if (bytes[position + ii] !== pattern[ii]) {
			return false;
		}
	}
	return true;
}

/** Whether `[ start, end )` of `bytes` is `name`, which is lowercase, in any case. */
function matchesHeaderName(bytes: Uint8Array, start: number, end: number, name: string): boolean {
	if (end - start !== name.length) {
		return false;
	}
	for (let ii = 0; ii < name.length; ++ii) {
		if ((bytes[start + ii]! | 0x20) !== StringCharCodeAt(name, ii)) {
			return false;
		}
	}
	return true;
}

function subarray(bytes: Uint8Array, start: number, end: number): Uint8Array {
	return new Uint8Array(TypedArrayBuffer(bytes), TypedArrayByteOffset(bytes) + start, end - start);
}

function bytesOf(string: string): Uint8Array {
	const bytes = new Uint8Array(string.length);
	for (let ii = 0; ii < string.length; ++ii) {
		bytes[ii] = StringCharCodeAt(string, ii);
	}
	return bytes;
}

const kDispositionName = bytesOf('form-data; name="');
const kDispositionFilename = bytesOf('; filename="');

// https://fetch.spec.whatwg.org/#dom-body-formdata
// https://www.rfc-editor.org/rfc/rfc7578
/**
 * Parses `multipart/form-data`, or returns `undefined` for bytes which aren't that. `boundary` is the
 * parameter of the MIME type. The files are views of `bytes`, which must not change afterwards.
 *
 * This takes what `encodeMultipartFormData` and the browsers make: each part has a
 * `Content-Disposition` which starts `form-data; name="..."`, with `; filename="..."` after it for a
 * file.
 * @internal
 */
export function parseMultipartFormData(bytes: Uint8Array, boundary: string): FormDataEntryList | undefined {
	const length = TypedArrayByteLength(bytes);
	const delimiter = bytesOf(`\r\n--${boundary}`);
	const list: FormDataEntryList = [];
	const isLineEnd = (position: number) => bytes[position] === kCarriageReturn && bytes[position + 1] === kLineFeed;
	const readQuoted = () => {
		const start = position;
		while (position < length && bytes[position] !== kQuote && bytes[position] !== kCarriageReturn && bytes[position] !== kLineFeed) {
			++position;
		}
		return bytes[position] === kQuote ? unescapeQuoted(utf8DecodeWithoutBOM(subarray(bytes, start, position++))) : undefined;
	};
	// Empty lines before the first delimiter are ignored
	let position = 0;
	while (isLineEnd(position)) {
		position += 2;
	}
	if (!matches(bytes, position, subarray(delimiter, 2, delimiter.length))) {
		return;
	}
	position += delimiter.length - 2;
	while (true) {
		// `--` after a delimiter ends the body, and whatever follows is ignored
		if (bytes[position] === kDash && bytes[position + 1] === kDash) {
			return list;
		} else if (!isLineEnd(position)) {
			return;
		}
		position += 2;

		// Headers, up to an empty line
		let name: string | undefined;
		let filename: string | undefined;
		let type: string | undefined;
		while (!isLineEnd(position)) {
			const nameStart = position;
			while (position < length && bytes[position] !== kColon && bytes[position] !== kCarriageReturn && bytes[position] !== kLineFeed) {
				++position;
			}
			if (bytes[position] !== kColon) {
				return;
			}
			const nameEnd = position++;
			while (bytes[position] === kSpace || bytes[position] === kTab) {
				++position;
			}
			if (matchesHeaderName(bytes, nameStart, nameEnd, "content-disposition")) {
				if (!matches(bytes, position, kDispositionName)) {
					return;
				}
				position += kDispositionName.length;
				name = readQuoted();
				if (name === undefined) {
					return;
				}
				if (matches(bytes, position, kDispositionFilename)) {
					position += kDispositionFilename.length;
					filename = readQuoted();
					if (filename === undefined) {
						return;
					}
				}
			}
			// The rest of the line
			const valueStart = position;
			while (position < length && bytes[position] !== kCarriageReturn && bytes[position] !== kLineFeed) {
				++position;
			}
			if (!isLineEnd(position)) {
				return;
			}
			if (matchesHeaderName(bytes, nameStart, nameEnd, "content-type")) {
				let valueEnd = position;
				while (valueEnd > valueStart && (bytes[valueEnd - 1] === kSpace || bytes[valueEnd - 1] === kTab)) {
					--valueEnd;
				}
				type = utf8DecodeWithoutBOM(subarray(bytes, valueStart, valueEnd));
			}
			position += 2;
		}
		if (name === undefined) {
			return;
		}
		position += 2;

		// The content, up to the next delimiter
		const start = position;
		while (position < length && !(bytes[position] === kCarriageReturn && matches(bytes, position, delimiter))) {
			++position;
		}
		if (position >= length) {
			return;
		}
		const content = subarray(bytes, start, position);
		position += delimiter.length;
		if (filename === undefined) {
			ArrayPush(list, name, utf8DecodeWithoutBOM(content));
		} else {
			const blob = createBlobInternalFromBytes(content, type ?? "text/plain");
			ArrayPush(list, name, new File(new InternalParameter({ blob, name: filename, lastModified: DateNow() })));
		}
	}
}

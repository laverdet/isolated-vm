// https://mimesniff.spec.whatwg.org/#understanding-mime-types
import { ArrayPush, StringCharCodeAt, StringSlice, StringToLowerCase } from "@isolated-vm/intrinsics";
import { isHttpTokenCode, isHttpWhitespace } from "@isolated-vm/runtime/fetch/http";

const kQuote = 0x22;
const kSlash = 0x2f;
const kSemicolon = 0x3b;
const kEquals = 0x3d;
const kBackslash = 0x5c;

// https://mimesniff.spec.whatwg.org/#mime-type
/** @internal */
export interface MimeType {
	/** Lowercase */
	readonly type: string;
	/** Lowercase */
	readonly subtype: string;
	/** Flat: `name, value, name, value, ...`, in the order they were given. Names are lowercase and unique. */
	readonly parameters: readonly string[];
}

// https://mimesniff.spec.whatwg.org/#http-quoted-string-token-code-point
function isHttpQuotedStringTokenCode(code: number): boolean {
	return code === 0x09 || (code >= 0x20 && code <= 0x7e) || (code >= 0x80 && code <= 0xff);
}

/** Whether `predicate` accepts every code unit of `string`. */
function isEach(string: string, predicate: (code: number) => boolean): boolean {
	for (let ii = 0; ii < string.length; ++ii) {
		if (!predicate(StringCharCodeAt(string, ii))) {
			return false;
		}
	}
	return true;
}

/** The position of the first `stop` or `orStop` in `[ position, end )`, or `end`. */
function findCode(input: string, position: number, end: number, stop: number, orStop = stop): number {
	for (let ii = position; ii < end; ++ii) {
		const code = StringCharCodeAt(input, ii);
		if (code === stop || code === orStop) {
			return ii;
		}
	}
	return end;
}

/** `position`, moved forward over HTTP whitespace, but not past `end`. */
function skipWhitespace(input: string, position: number, end: number): number {
	let skipped = position;
	while (skipped < end && isHttpWhitespace(StringCharCodeAt(input, skipped))) {
		++skipped;
	}
	return skipped;
}

/** `end`, moved back over HTTP whitespace, but not past `start`. */
function trimEnd(input: string, start: number, end: number): number {
	let trimmed = end;
	while (trimmed > start && isHttpWhitespace(StringCharCodeAt(input, trimmed - 1))) {
		--trimmed;
	}
	return trimmed;
}

// https://mimesniff.spec.whatwg.org/#parse-a-mime-type
/**
 * Parses `input`, whose code units are bytes when it comes from a header value. `undefined` is
 * failure.
 * @internal
 */
export function parseMimeType(input: string): MimeType | undefined {
	let position = skipWhitespace(input, 0, input.length);
	const end = trimEnd(input, position, input.length);

	// `type "/"`
	const typeEnd = findCode(input, position, end, kSlash);
	const type = StringSlice(input, position, typeEnd);
	if (typeEnd === end || type.length === 0 || !isEach(type, isHttpTokenCode)) {
		return undefined;
	}
	position = typeEnd + 1;

	// `subtype`, up to the parameters
	const subtypeEnd = findCode(input, position, end, kSemicolon);
	const subtype = StringSlice(input, position, trimEnd(input, position, subtypeEnd));
	if (subtype.length === 0 || !isEach(subtype, isHttpTokenCode)) {
		return undefined;
	}
	position = subtypeEnd;

	// `*( ";" name "=" value )`
	const parameters: string[] = [];
	while (position < end) {
		// Past the ";"
		position = skipWhitespace(input, position + 1, end);
		const nameEnd = findCode(input, position, end, kSemicolon, kEquals);
		const name = StringToLowerCase(StringSlice(input, position, nameEnd));
		position = nameEnd;
		if (position === end) {
			break;
		} else if (StringCharCodeAt(input, position) === kSemicolon) {
			// A name with no value
			continue;
		}
		// Past the "="
		if (++position === end) {
			break;
		}
		let value: string;
		if (StringCharCodeAt(input, position) === kQuote) {
			// https://fetch.spec.whatwg.org/#collect-an-http-quoted-string
			value = "";
			++position;
			while (true) {
				const chunkEnd = findCode(input, position, end, kQuote, kBackslash);
				value += StringSlice(input, position, chunkEnd);
				position = chunkEnd;
				if (position === end || StringCharCodeAt(input, position++) === kQuote) {
					break;
				}
				// A backslash takes the next code unit as it is, and a trailing one stands for itself
				if (position === end) {
					value += "\\";
					break;
				}
				value += input[position++]!;
			}
			// Anything between the closing quote and the next ";" is dropped
			position = findCode(input, position, end, kSemicolon);
		} else {
			const valueEnd = findCode(input, position, end, kSemicolon);
			value = StringSlice(input, position, trimEnd(input, position, valueEnd));
			position = valueEnd;
			if (value.length === 0) {
				continue;
			}
		}
		// The first parameter of a name wins
		if (
			name.length !== 0 && isEach(name, isHttpTokenCode) &&
			isEach(value, isHttpQuotedStringTokenCode) &&
			getMimeTypeParameter(parameters, name) === undefined
		) {
			ArrayPush(parameters, name, value);
		}
	}
	return { type: StringToLowerCase(type), subtype: StringToLowerCase(subtype), parameters };
}

/** The value of the parameter `name`, which is lowercase. */
function getMimeTypeParameter(parameters: readonly string[], name: string): string | undefined {
	for (let ii = 0; ii < parameters.length; ii += 2) {
		if (parameters[ii] === name) {
			return parameters[ii + 1];
		}
	}
	return undefined;
}

/** The value of the parameter `name` of `mimeType`, which is lowercase. */
/** @internal */
export function mimeTypeParameter(mimeType: MimeType, name: string): string | undefined {
	return getMimeTypeParameter(mimeType.parameters, name);
}

// https://mimesniff.spec.whatwg.org/#mime-type-essence
/** @internal */
export function mimeTypeEssence(mimeType: MimeType): string {
	return `${mimeType.type}/${mimeType.subtype}`;
}

// https://mimesniff.spec.whatwg.org/#serialize-a-mime-type
/** @internal */
export function serializeMimeType(mimeType: MimeType): string {
	const { parameters } = mimeType;
	let serialization = mimeTypeEssence(mimeType);
	for (let ii = 0; ii < parameters.length; ii += 2) {
		let value = parameters[ii + 1]!;
		if (value.length === 0 || !isEach(value, isHttpTokenCode)) {
			// Quoted, with a backslash before each quote and backslash
			let quoted = "";
			let start = 0;
			for (let jj = 0; jj < value.length; ++jj) {
				const code = StringCharCodeAt(value, jj);
				if (code === kQuote || code === kBackslash) {
					quoted += `${StringSlice(value, start, jj)}\\`;
					start = jj;
				}
			}
			value = `"${quoted}${StringSlice(value, start)}"`;
		}
		serialization += `;${parameters[ii]!}=${value}`;
	}
	return serialization;
}

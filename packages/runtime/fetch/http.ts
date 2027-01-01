// Code unit classes of HTTP, shared by headers and MIME types

// https://httpwg.org/specs/rfc9110.html#tokens
/** @internal */
export function isHttpTokenCode(code: number): boolean {
	return (
		// "^", "_", "`", and lowercase letters
		(code >= 0x5e && code <= 0x7a) ||
		// Uppercase letters
		(code >= 0x41 && code <= 0x5a) ||
		// Digits
		(code >= 0x30 && code <= 0x39) ||
		// "!" through ".", except `"`, "(", ")", ","
		(code >= 0x21 && code <= 0x2e && code !== 0x22 && code !== 0x28 && code !== 0x29 && code !== 0x2c) ||
		// "|", "~"
		code === 0x7c || code === 0x7e
	);
}

// https://fetch.spec.whatwg.org/#http-whitespace
/** @internal */
export function isHttpWhitespace(code: number): boolean {
	return code === 0x20 || code === 0x09 || code === 0x0a || code === 0x0d;
}

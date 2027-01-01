import { test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

// The parser has no global of its own
const options = {
	packages: import.meta,
	install: `
		import { mimeTypeEssence, mimeTypeParameter, parseMimeType, serializeMimeType } from "@isolated-vm/runtime/mimesniff";
		globalThis.mimesniff = { mimeTypeEssence, mimeTypeParameter, parseMimeType, serializeMimeType };`,
};

declare const mimesniff: typeof import("@isolated-vm/runtime/mimesniff");

await test("mime type", async () => {
	await using vm = await TestAgent.create(options);
	await vm.unsafeScript(() => {
		const { mimeTypeEssence, mimeTypeParameter, parseMimeType, serializeMimeType } = mimesniff;
		const roundTrip = (input: string) => {
			const mimeType = parseMimeType(input);
			return mimeType && serializeMimeType(mimeType);
		};
		const mimeType = parseMimeType(" Text/HTML ; Charset=\"utf-8\"; x=a b; charset=gbk; y ")!;
		assert.equal(mimeTypeEssence(mimeType), "text/html");
		assert.equal(mimeTypeParameter(mimeType, "charset"), "utf-8");
		// The first `charset` wins, a value which isn't a token is quoted, and a name with no value is dropped
		assert.equal(serializeMimeType(mimeType), 'text/html;charset=utf-8;x="a b"');
		assert.equal(roundTrip('text/plain;a="\\"\\\\";b="";c="unterminated\\'), 'text/plain;a="\\"\\\\";b="";c="unterminated\\\\"');
		assert.equal(roundTrip("text/plain;charset=gbk;"), "text/plain;charset=gbk");
		assert.equal(roundTrip('text/plain;a="x"ignored;b=1'), "text/plain;a=x;b=1");
		for (const input of [ "", "text", "text/", "/plain", "te xt/plain", "text/pl ain", "text/plain\u0100" ]) {
			assert.equal(parseMimeType(input), undefined);
		}
	});
});

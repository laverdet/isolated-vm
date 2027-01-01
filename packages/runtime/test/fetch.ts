import { describe, test } from "node:test";
import { TestAgent } from "@isolated-vm/experimental/test/fixtures";

// The realm has the fetch runtime installed
const options = {
	packages: import.meta,
	install: `import "@isolated-vm/runtime/fetch/install";`,
};

await describe("headers", async () => {
	await test("conversion", async () => {
		await using vm = await TestAgent.create(options);
		await vm.unsafeScript(() => {
			const headers = new Headers();
			assert.equal(Object.prototype.toString.call(headers), "[object Headers]");
			assert.equal(Object.prototype.toString.call(headers.entries()), "[object Headers Iterator]");
			assert.throws(() => new Headers([ [ "name", "value", "extra" ] ] as never), TypeError);
			// `@@iterator` is read once
			let reads = 0;
			const init = {
				get [Symbol.iterator]() {
					++reads;
					return function*() { yield [ "name", "value" ]; };
				},
			};
			assert.equal(new Headers(init as never).get("name"), "value");
			assert.equal(reads, 1);
			// The last code unit which is a byte
			headers.append("name", "\u00ff");
			assert.equal(headers.get("name"), "\u00ff");
		});
	});
});

// The encoder and parser have no global of their own until there are bodies
const multipartOptions = {
	packages: import.meta,
	install: `
		import "@isolated-vm/runtime/fileapi/install";
		import "@isolated-vm/runtime/xhr/install";
		import { encodeMultipartFormData, parseMultipartFormData } from "@isolated-vm/runtime/fetch/multipart";
		import { InternalParameter } from "@isolated-vm/runtime/webidl";
		import { getFormDataEntryList } from "@isolated-vm/runtime/xhr/form-data";
		globalThis.multipart = {
			encode: formData => new Blob(new InternalParameter(encodeMultipartFormData(getFormDataEntryList(formData)))),
			parse: (bytes, boundary) => {
				const list = parseMultipartFormData(bytes, boundary);
				return list && new FormData(new InternalParameter(list));
			},
		};`,
};

declare const multipart: {
	encode: (formData: FormData) => Blob;
	parse: (bytes: Uint8Array, boundary: string) => FormData | undefined;
};

await describe("multipart", async () => {
	await test("round trip", async () => {
		await using vm = await TestAgent.create(multipartOptions);
		await vm.unsafeModule(async () => {
			const formData = new FormData();
			formData.append("te\nxt", "a\rb\nc\r\nd");
			formData.append('"quoted"', new Blob([ "\r\n--" ]), "fi\r\nle\".txt");
			formData.append("typed", new File([ new Uint8Array([ 0xff ]) ], "€", { type: "image/png" }));
			formData.append("last", "");
			const blob = multipart.encode(formData);
			const boundary = /^multipart\/form-data; boundary=(?<boundary>-{4}FormBoundary[0-9A-Za-z]{24})$/.exec(blob.type)!.groups!.boundary!;
			assert.notEqual(multipart.encode(formData).type, blob.type);
			assert.equal(await multipart.encode(new FormData()).slice(42).text(), "--\r\n");
			const parsed = multipart.parse(await blob.bytes(), boundary)!;
			assert.deepEqual([ ...parsed.keys() ], [ "te\r\nxt", '"quoted"', "typed", "last" ]);
			assert.equal(parsed.get("te\r\nxt"), "a\r\nb\r\nc\r\nd");
			const quoted = parsed.get('"quoted"') as File;
			assert.equal(quoted.name, "fi\r\nle\".txt");
			assert.equal(quoted.type, "application/octet-stream");
			assert.equal(await quoted.text(), "\r\n--");
			const typed = parsed.get("typed") as File;
			assert.equal(typed.name, "€");
			assert.equal(typed.type, "image/png");
			assert.deepEqual([ ...await typed.bytes() ], [ 0xff ]);
			assert.equal(parsed.get("last"), "");
		});
	});

	await test("parse", async () => {
		await using vm = await TestAgent.create(multipartOptions);
		await vm.unsafeModule(async () => {
			const parse = (...lines: string[]) => {
				// A view with an offset, to see that positions are relative to it
				const text = lines.join("\r\n");
				const bytes = new Uint8Array(text.length + 3).subarray(3);
				for (let ii = 0; ii < text.length; ++ii) {
					bytes[ii] = text.charCodeAt(ii);
				}
				return multipart.parse(bytes, "b");
			};
			const entries = async (formData: FormData | undefined) => formData && Promise.all(Array.from(formData, async ([ name, value ]) =>
				typeof value === "string" ? [ name, value ] : [ name, value.name, value.type, await value.text() ]));
			assert.deepEqual(await entries(parse("--b--")), []);
			assert.deepEqual(await entries(parse("", "", "--b--", "epilogue")), []);
			assert.deepEqual(await entries(parse(
				"--b",
				'content-disposition:form-data; name="a"',
				"X-Other: ignored",
				"Content-Type: also/ignored",
				"",
				"\u00ef\u00bb\u00bf\u00e2\u0082\u00ac",
				"--c",
				"--b",
				'Content-Disposition: \tform-data; name="f"; filename="n%22%0A%0D%2f%0a"; other',
				"",
				"",
				"--b",
				'Content-Disposition: form-data; name="g"; filename=""',
				"CONTENT-TYPE: Text/Plain; charset=x \t",
				"",
				"--",
				"--b--",
			)), [
				[ "a", "\ufeff€\r\n--c" ],
				[ "f", 'n"\n\r%2f%0a', "text/plain", "" ],
				[ "g", "", "text/plain; charset=x", "--" ],
			]);
			const part = [ 'Content-Disposition: form-data; name="a"', "", "value" ];
			assert.equal((await entries(parse("--b", ...part, "--b--")))!.length, 1);
			for (const lines of [
				[ "" ],
				[ "--b" ],
				[ "--c--" ],
				[ "preamble", "--b--" ],
				[ "--b", ...part ],
				[ "--b", ...part, "--b" ],
				[ "--b", ...part, "--b-" ],
				[ "--b", ...part, "--bb--" ],
				[ "--b", "", "value", "--b--" ],
				[ "--b", "Content-Type: text/plain", "", "value", "--b--" ],
				[ "--b", "Content-Disposition", "", "value", "--b--" ],
				[ "--b", 'Content-Disposition: form-data; name="a', "", "value", "--b--" ],
				[ "--b", 'Content-Disposition: form-data; name="a"; filename="f', "", "value", "--b--" ],
				[ "--b", "Content-Disposition: form-data; name=a", "", "value", "--b--" ],
				[ "--b", 'Content-Disposition: attachment; name="a"', "", "value", "--b--" ],
				[ "--b", 'Content-Disposition: form-data; name="a"\n', "value", "--b--" ],
			]) {
				assert.equal(parse(...lines), undefined);
			}
		});
	});
});

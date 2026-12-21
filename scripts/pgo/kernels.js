/* eslint-disable no-new-func */
// PGO training kernels for `v8_train`, run under d8. These lean on V8's C++ runtime (parser, JSON,
// regexp, string hashing, Intl, GC, Error.stack, number formatting) rather than JIT-compiled JS,
// which is where compiler PGO of the monolith pays off and where JetStream is thin. Each kernel
// runs a warmup plus a few timed repetitions; the times are printed for the build log.
const kernels = (() => {
	let seed = 0x9e3779b9;
	function rnd() {
		seed ^= seed << 13; seed >>>= 0;
		seed ^= seed >>> 17;
		seed ^= seed << 5; seed >>>= 0;
		return seed / 0x100000000;
	}

	const words = Array.from({ length: 5000 }, (_, i) => `w${i.toString(36)}_${(rnd() * 1e6 | 0).toString(36)}`);
	const bigObj = Array.from({ length: 2000 }, (_, i) => ({
		id: i, name: words[i % words.length], tags: [ words[(i * 7) % 5000], words[(i * 13) % 5000] ],
		pos: { x: rnd() * 100, y: rnd() * 100 }, active: i % 3 === 0, note: null,
	}));
	const bigJson = JSON.stringify(bigObj);
	const text = words.join(" ") + " foo@bar.com 123-456-7890 " + words.slice(0, 500).join(", ");
	const source = Array.from({ length: 300 }, (_, i) => `
		function fn${i}(a, b) {
			const o = { x: a, y: b, z: a + b };
			let s = 0;
			for (let j = 0; j < 10; ++j) { s += o.x * j + o.y - o.z; if (s > 1e6) s = 0; }
			return \`\${s}:\${i}\`;
		}`).join("\n") + "\nfn0(1, 2);";

	return [
		{ name: "json.parse", iters: 60, fn: n => { let s = 0; for (let i = 0; i < n; ++i) s += JSON.parse(bigJson).length; return s; } },
		{ name: "json.stringify", iters: 60, fn: n => { let s = 0; for (let i = 0; i < n; ++i) s += JSON.stringify(bigObj).length; return s; } },
		{ name: "regexp.exec", iters: 100, fn: n => {
			let c = 0;
			for (let i = 0; i < n; ++i) {
				c += (text.match(/\bw[0-9a-z]+_[0-9a-z]+\b/g) ?? []).length;
				c += /([a-z]+)@([a-z]+)\.com/.exec(text)?.index ?? 0;
				c += text.replace(/\d{3}-\d{3}-\d{4}/g, "[tel]").length;
				c += text.split(/,\s*/).length;
			}
			return c;
		} },
		{ name: "string.hash.map", iters: 40, fn: n => {
			let c = 0;
			for (let i = 0; i < n; ++i) {
				const m = new Map();
				for (const w of words) m.set(w + i, w.length);
				for (const w of words) c += m.get(w + i);
				const o = {};
				for (const w of words) o[w + (i & 7)] = i;
				c += Object.keys(o).length;
			}
			return c;
		} },
		{ name: "string.ops", iters: 40, fn: n => {
			let c = 0;
			for (let i = 0; i < n; ++i) {
				let s = "";
				for (let j = 0; j < 2000; ++j) s += words[j] + ",";
				c += s.toUpperCase().indexOf("W1_") + s.split(",").length + s.trim().length + s.normalize("NFC").length;
				c += encodeURIComponent(s).length;
			}
			return c;
		} },
		{ name: "math.transcendental", iters: 3_000_000, fn: n => {
			let s = 0;
			for (let i = 1; i < n; ++i) s += Math.sin(i) * Math.cos(i) + Math.atan2(i, 3) + i ** 0.37 + Math.log(i) + Math.exp(i % 10);
			return s;
		} },
		{ name: "number.format", iters: 400_000, fn: n => {
			let c = 0;
			for (let i = 0; i < n; ++i) c += (i * 1.001).toFixed(3).length + (i / 7).toString().length + parseFloat("3.14159" + i) + Number("0x" + i.toString(16));
			return c;
		} },
		{ name: "intl", iters: 40, fn: n => {
			const nf = new Intl.NumberFormat("en-US", { style: "currency", currency: "USD" });
			const df = new Intl.DateTimeFormat("en-US", { dateStyle: "medium", timeStyle: "short" });
			const col = new Intl.Collator("de");
			const sorted = words.slice(0, 1000);
			let c = 0;
			for (let i = 0; i < n; ++i) {
				c += nf.format(i * 1234.5).length + df.format(new Date(i * 1e7)).length;
				sorted.sort(col.compare);
				c += "İstanbul".toLocaleLowerCase("tr").length;
			}
			return c;
		} },
		{ name: "error.stack", iters: 20_000, fn: n => {
			let c = 0;
			function f(d) { if (d === 0) throw new Error("boom"); return f(d - 1) + 1; }
			for (let i = 0; i < n; ++i) { try { f(30); } catch (e) { c += e.stack.length; } }
			return c;
		} },
		{ name: "parse.compile", iters: 60, fn: n => {
			let c = 0;
			for (let i = 0; i < n; ++i) c += new Function(source + `//${i}`).toString().length;
			return c;
		} },
		{ name: "gc.churn", iters: 4_000_000, fn: n => {
			let keep = [];
			let c = 0;
			for (let i = 0; i < n; ++i) {
				const o = { a: i, b: [ i, i + 1, i + 2 ], c: { d: "x" + i } };
				keep.push(o);
				if (keep.length > 20000) { c += keep.length; keep = []; }
			}
			return c + keep.length;
		} },
		{ name: "array.sort.cmp", iters: 20, fn: n => {
			let c = 0;
			for (let i = 0; i < n; ++i) {
				const a = Array.from({ length: 20000 }, () => rnd() * 1e6 | 0);
				a.sort((x, y) => x - y);
				c += a[5];
			}
			return c;
		} },
	];
})();

const reps = 3;
for (const { name, fn, iters } of kernels) {
	fn(iters);
	let best = Infinity;
	for (let r = 0; r < reps; ++r) {
		const t0 = performance.now();
		fn(iters);
		best = Math.min(best, performance.now() - t0);
	}
	print(`${name}\t${best.toFixed(1)}ms`);
}

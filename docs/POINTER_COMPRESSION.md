Pointer Compression
===================

**Note**: This article was written by Claude as a simple case study

**TLDR**: For many workloads memory usage will be lower under isolated-vm compared to nodejs (and
legacy isolated-vm), and for some workload it may even be faster.

---

`@isolated-vm/experimental` ships its own copy of v8, and that copy is built with [pointer
compression](https://v8.dev/blog/pointer-compression). nodejs's v8 is not. This document is about
what that means for the code running inside an agent, with one benchmark that shows the effect
clearly in both directions.

What it is
----------

Every JavaScript value in v8 is a *tagged* word: either a small integer or a pointer into the heap.
Without compression that word is 8 bytes. With compression it is 4 bytes, holding a 32-bit offset
from the base of a 4GB reservation called the *cage*. Every object header, every property slot,
every array element, and every field of every internal structure shrinks by half. The cost is that
each pointer load must add the cage base back before it can be dereferenced.

The v8 team reported heap memory reductions of up to 43% across the Chrome page set. nodejs
has never enabled it because the 4GB cage caps the heap, and plenty of nodejs deployments want a
larger heap than that. An agent in `@isolated-vm/experimental` gets its own cage, so the cap is 4GB
per agent.

Smaller objects should mean better cache behavior, and that is the half of the story worth
measuring. The benchmark below is a pathological case chosen to make the memory system the
bottleneck.

The benchmark
-------------

A circular linked list is built, shuffled so that consecutive nodes are at unrelated addresses, and
then walked 100 million times. Each hop is a load whose address depends on the previous load, so the
CPU can not run ahead: the loop runs at exactly the latency of wherever the next node happens to be
in the memory hierarchy. The number of nodes sets the working set, and the same source text is run
either by nodejs directly or inside an agent.

```ts
// $ node bench.mts <node|ivm> <nodes>
import { Agent, expect, expectComplete } from "@isolated-vm/experimental";

const [ , , runtime, count ] = process.argv;
const nodes = Number(count);
const hops = 100_000_000;

// Builds a circular linked list whose nodes are shuffled in memory, then walks it. Every hop is
// a dependent load from an unpredictable address.
const source = `
	const nodes = Array.from({ length: ${nodes} }, (_, i) => ({ next: null, value: i & 0xff }));
	// The objects stay in allocation order; a shuffled index array defines the list order. If the
	// objects themselves were shuffled, a copying garbage collector could reorder them back into list
	// order and the walk would become sequential.
	const order = Uint32Array.from(nodes, (_, i) => i);
	let seed = 0x9e3779b9;
	const rand = () => { seed ^= seed << 13; seed ^= seed >>> 17; seed ^= seed << 5; return seed >>> 0; };
	for (let i = order.length - 1; i > 0; --i) {
		const j = rand() % (i + 1);
		const t = order[i]; order[i] = order[j]; order[j] = t;
	}
	for (let i = 0; i < order.length; ++i) nodes[order[i]].next = nodes[order[(i + 1) % order.length]];

	function walk(head, hops) {
		let node = head, sum = 0;
		for (let i = 0; i < hops; ++i) { sum += node.value; node = node.next; }
		return sum;
	}
	// The first call pays for JIT tier-up, so it is discarded
	const times = [];
	for (let i = 0; i < 5; ++i) {
		const start = Date.now();
		walk(nodes[order[0]], ${hops});
		times.push(Date.now() - start);
	}
	JSON.stringify(Math.min(...times.slice(1)));
`;

const run = async (): Promise<string> => {
	if (runtime === "node") {
		return (0, eval)(source) as string;
	} else {
		await using agent = await Agent.create();
		const realm = expect(await agent.createRealm());
		const script = expectComplete(await agent.compileScript(source));
		return expectComplete(await script.run(realm)) as string;
	}
};
console.log(`${runtime} ${nodes} nodes: ${await run()}ms`);
```

A node is `{ next, value }`: a map, a properties pointer, an elements pointer, and two in-object
fields. That is 40 bytes uncompressed and 20 bytes compressed, so twice as many nodes fit in every
cache level, and 3 nodes fit in a 64-byte cache line instead of 1.6.

Results
-------

Measured on an aarch64 Linux VM on Apple silicon. nodejs v26.10.0 (v8 14.6) against
`@isolated-vm/experimental` with v8 15.7. Times are the best of 4 walks of 100 million hops.

| nodes      | list size (nodejs / agent) | nodejs  | agent   | ratio |
|------------|----------------------------|---------|---------|-------|
| 1,000      | 40KB / 20KB                |    82ms |   125ms | 1.52x |
| 10,000     | 400KB / 200KB              |   583ms |   308ms | 0.53x |
| 100,000    | 4MB / 2MB                  |   836ms |   812ms | 0.97x |
| 1,000,000  | 40MB / 20MB                |  7964ms |  2827ms | 0.35x |
| 10,000,000 | 400MB / 200MB              | 16376ms | 12019ms | 0.73x |
| 30,000,000 | 1.2GB / 600MB              | 16602ms | 14495ms | 0.87x |

Three regimes are visible:

- **Everything fits in L1 (1,000 nodes).** The agent is slower. Decompressing a pointer is one
  extra `add` in the dependency chain of every hop, and there is nothing for the smaller footprint
  to buy back when the uncompressed list already fits in L1.
- **The working set straddles a cache boundary (10,000 and 1 million nodes).** The agent wins, by
  2x and then by nearly 3x. The compressed list fits in a cache level that the uncompressed list has
  spilled out of, so a hop that costs a round trip to the next level in nodejs costs a hit in the
  agent. At 100,000 nodes both lists happen to land in the same level and the two runtimes tie.
- **Neither fits anywhere (10 million nodes and up).** Both runtimes pay a DRAM round trip on nearly
  every hop and the gap narrows. Compression still helps through TLB reach and the occasional partial
  cache hit, but the pointer size has stopped being the variable that matters.

The memory difference is what you would expect from the object layout. Measuring the process's
resident set before and after the build step, the 10 million node list costs nodejs about 500MB and
the agent about 300MB; at 30 million nodes it is 1.4GB against 770MB.

Other shapes
------------

The list walk isolates latency. Other pointer-heavy kernels on the same machine show the same
direction with the bandwidth and garbage collector effects added in:

| kernel                                                                        | nodejs | agent | ratio |
|-------------------------------------------------------------------------------|--------|-------|-------|
| Sum two fields over 20 million small objects, 10 sequential passes            |  217ms | 142ms | 0.65x |
| Traverse a binary tree of 16 million nodes, 5 passes                          |  293ms | 186ms | 0.63x |
| Build and drop 40 trees of 500k nodes while a 16 million node tree stays live |  626ms | 175ms | 0.28x |

The last row is the garbage collector: every full mark has to walk the live tree, and the live tree
is half the bytes. nodejs's time on that kernel also varied by nearly 3x between runs, while the
agent's did not.

Caveats
-------

This is not a controlled experiment on pointer compression alone. The two runtimes differ in v8
version (14.6 against 15.7), build configuration, and embedder. The L1-resident case is the
strongest evidence that the memory system is what moves these numbers: the same loop, running the
same optimized code shape, loses in the agent when memory does not matter and wins when it does. A
proper A/B would need a v8 15.7 build with compression turned off.

None of this means sandboxed code is faster in general. Compute-bound code, code with a small
working set, and code that spends its time in host calls will see no benefit and will pay the
decompression tax. The win shows up for code that is bound by the size of its own object graph:
large caches, big trees, graph algorithms, and anything that keeps a lot of live objects around
while the garbage collector works.

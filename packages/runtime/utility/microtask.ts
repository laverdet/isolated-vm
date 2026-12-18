import { agent } from "isolated-vm:runtime";

const { enqueueMicrotask } = agent;

/**
 * Returns a function which enqueues `callback` as a microtask, unless it's already enqueued. Any
 * number of requests made in one task result in one invocation, after the task's synchronous work.
 * @internal
 */
export function makeMicrotaskDebounce(callback: () => void): () => void {
	let enqueued = false;
	const run = () => {
		enqueued = false;
		callback();
	};
	return () => {
		if (!enqueued) {
			enqueued = true;
			enqueueMicrotask(run);
		}
	};
}

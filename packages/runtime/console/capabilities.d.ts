declare module "isolated-vm:capability/console" {
	/**
	 * Hands the host one console message. `level` is 0 for `log`-like output, 1 for `warn`, and 2 for
	 * `error`-like output. `text` is the formatted message, possibly spanning lines, without a
	 * trailing newline.
	 */
	// https://console.spec.whatwg.org/#loglevel-severity
	export function write(level: 0 | 1 | 2, text: string): void;
}

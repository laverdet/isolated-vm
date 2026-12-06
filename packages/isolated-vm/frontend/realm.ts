import { extend } from "@isolated-vm/experimental/utility/object";
import { Realm } from "./frontend.js";

export { Realm };

extend(Realm, {
	[Symbol.dispose](this: Realm) {
		this.release();
	},
});

import "@isolated-vm/intrinsics/install";
import { DOMException } from "@isolated-vm/runtime/html/exception";
import { exposeInterface } from "@isolated-vm/runtime/webidl";

exposeInterface(DOMException);

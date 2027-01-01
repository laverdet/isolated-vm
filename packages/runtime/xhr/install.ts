import "@isolated-vm/intrinsics/install";
import { exposeInterface } from "@isolated-vm/runtime/webidl";
import { FormData } from "@isolated-vm/runtime/xhr";

exposeInterface(FormData);

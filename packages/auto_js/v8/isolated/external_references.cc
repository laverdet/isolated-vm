module v8_js;
import :isolated.external_references;

namespace js::iv8::isolated {

external_references::external_references(std::uint64_t identity, std::span<const std::intptr_t> addresses) :
		identity_{identity},
		table_{[ & ] -> std::vector<std::intptr_t> {
			auto table = std::vector<std::intptr_t>{};
			table.reserve(addresses.size() + 2);
			table.append_range(addresses);
			return table;
		}()} {
	table_.push_back(reinterpret_cast<std::intptr_t>(&module_record::synthetic_evaluation_steps));
	table_.push_back(0);
}

} // namespace js::iv8::isolated

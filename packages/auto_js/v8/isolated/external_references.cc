module v8_js;
import :isolated.external_references;

namespace js::iv8::isolated {

external_references::external_references(std::uint64_t identity, std::span<const std::intptr_t> addresses) :
		identity_{identity} {
	table_.reserve(addresses.size() + 2);
	table_.append_range(addresses);
	table_.push_back(reinterpret_cast<std::intptr_t>(&module_record::synthetic_evaluation_steps));
	table_.push_back(0);
}

external_references::external_references(const external_references& base, std::uint64_t identity, std::span<const std::intptr_t> addresses) :
		identity_{util::combine_hashes(base.identity_, identity)} {
	table_.reserve(base.table_.size() + addresses.size());
	table_.append_range(std::span{base.table_}.subspan(0, base.table_.size() - 1));
	table_.append_range(addresses);
	table_.push_back(0);
}

} // namespace js::iv8::isolated

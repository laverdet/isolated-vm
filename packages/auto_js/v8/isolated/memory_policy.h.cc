export module v8_js:isolated.memory_policy;
import :isolated.executor;
import :transfer_allocator;
import std;
import util;
import v8;

namespace js::iv8::isolated {

export class memory_policy {
	protected:
		~memory_policy() = default;

	public:
		struct create_params;
		class allocator : public v8::ArrayBuffer::Allocator, public transfer_allocator {};

		// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
		class none;
		// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor)
		class limited;

		virtual auto initialize(executor& executor) -> void = 0;
		virtual auto disposed() -> void = 0;
		virtual auto make_create_params() -> create_params = 0;
		using covariant = util::covariant_value<memory_policy, none, limited>;
};

struct memory_policy::create_params {
		std::shared_ptr<memory_policy::allocator> allocator;
		v8::ResourceConstraints constraints;
};

class memory_policy::none final : public memory_policy {
	public:
		auto initialize(executor& /*executor*/) -> void override {};
		auto disposed() -> void override {};
		auto make_create_params() -> create_params override;

	private:
		class allocator;
};

class memory_policy::limited final : public memory_policy {
	public:
		explicit limited(std::size_t memory_limit_bytes);
		auto initialize(executor& executor) -> void override;
		auto disposed() -> void override;
		auto make_create_params() -> create_params override;

	private:
		class allocator;

		std::size_t memory_limit_;
		std::shared_ptr<allocator> allocator_;
};

} // namespace js::iv8::isolated

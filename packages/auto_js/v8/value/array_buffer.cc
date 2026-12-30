module v8_js;
import :array_buffer;
import std;

namespace js::iv8 {

template <class Type>
auto share_data_block(v8::Local<Type> buffer) -> js::data_block {
	auto backing_store = buffer->GetBackingStore();
	auto* data = reinterpret_cast<std::byte*>(backing_store->Data());
	auto byte_length = backing_store->ByteLength();
	return js::data_block{byte_length, js::data_block::shared_pointer_type{std::move(backing_store), data}};
}

// Invoke `operation` with the `v8::ArrayBuffer` or `v8::SharedArrayBuffer` that a data block actually is
auto visit_data_block(v8::Local<iv8::DataBlock> block, auto operation) {
	if (block->IsSharedArrayBuffer()) {
		return operation(block.As<v8::SharedArrayBuffer>());
	} else {
		return operation(block.As<v8::ArrayBuffer>());
	}
}

// `value_for_data_block`
auto value_for_data_block::byte_length() const -> std::size_t {
	return visit_data_block(*this, [](auto buffer) -> std::size_t { return buffer->ByteLength(); });
}

auto value_for_data_block::data() const -> std::byte* {
	return visit_data_block(*this, [](auto buffer) -> std::byte* { return static_cast<std::byte*>(buffer->Data()); });
}

value_for_data_block::operator js::data_block() const {
	return visit_data_block(*this, [](auto buffer) -> js::data_block { return share_data_block(buffer); });
}

value_for_data_block::operator std::span<std::byte>() const {
	return visit_data_block(*this, [](auto buffer) -> std::span<std::byte> {
		return {static_cast<std::byte*>(buffer->Data()), buffer->ByteLength()};
	});
}

// `value_for_array_buffer`
value_for_array_buffer::operator js::data_block() const {
	return share_data_block(v8::Local{*this});
}

// `value_for_shared_array_buffer`
value_for_shared_array_buffer::operator js::shared_array_buffer() const {
	return js::shared_array_buffer{js::data_block{*this}};
}

value_for_shared_array_buffer::operator js::data_block() const {
	return share_data_block(v8::Local{*this});
}

} // namespace js::iv8

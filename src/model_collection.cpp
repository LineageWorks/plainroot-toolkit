#include "model_collection_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace plainroot::toolkit::model {

void copy_error(char *buffer, size_t capacity, std::string_view error) noexcept {
  if (buffer == nullptr || capacity == 0) return;
  const auto size = std::min(error.size(), capacity - 1);
  if (size > 0) std::memcpy(buffer, error.data(), size);
  buffer[size] = '\0';
}

namespace {

constexpr uint32_t kMaximumModelCollections = 16;
constexpr uint32_t kMaximumModelFields = 32;
constexpr uint32_t kMaximumModelItems = 256;
constexpr size_t kMaximumModelKeyTextBytes = 128;
constexpr size_t kMaximumModelFieldTextBytes = 4096;
constexpr size_t kMaximumModelSnapshotBytes = 1024 * 1024;
constexpr size_t kMaximumBindingBytes = 128;
constexpr size_t kMaximumModelFieldNameBytes = 64;

bool valid_model_value_type(uint32_t value_type) noexcept {
  return value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT ||
         value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL ||
         value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_I64 ||
         value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_U64 ||
         value_type == PLAINROOT_TOOLKIT_MODEL_VALUE_F64;
}

bool charge_model_snapshot(size_t *aggregate_bytes, size_t bytes,
                           std::string *error) {
  if (bytes > kMaximumModelSnapshotBytes ||
      *aggregate_bytes > kMaximumModelSnapshotBytes - bytes) {
    *error = "model snapshot exceeds its aggregate byte limit";
    return false;
  }
  *aggregate_bytes += bytes;
  return true;
}

bool copy_model_value(const plainroot_toolkit_model_value_v1 &source,
                      uint32_t expected_type, size_t maximum_text_bytes,
                      ModelScalar *output, size_t *aggregate_bytes,
                      std::string *error) {
  if (source.struct_size < sizeof(source) ||
      source.value_type != expected_type || !valid_model_value_type(expected_type)) {
    *error = "model value has an invalid size or does not match its field type";
    return false;
  }
  switch (expected_type) {
    case PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT: {
      const auto &text = source.value.text;
      if ((text.size != 0 && text.data == nullptr) ||
          text.size > maximum_text_bytes ||
          !charge_model_snapshot(aggregate_bytes, text.size, error)) {
        *error = "model text is missing or exceeds its byte limit";
        return false;
      }
      const std::string_view value(text.data == nullptr ? "" : text.data,
                                   text.size);
      if (!valid_utf8(value)) {
        *error = "model text must be valid UTF-8";
        return false;
      }
      *output = std::string(value);
      return true;
    }
    case PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL:
      if (source.value.boolean > 1) {
        *error = "model boolean values must be zero or one";
        return false;
      }
      *output = source.value.boolean != 0;
      return true;
    case PLAINROOT_TOOLKIT_MODEL_VALUE_I64:
      *output = source.value.i64;
      return true;
    case PLAINROOT_TOOLKIT_MODEL_VALUE_U64:
      *output = source.value.u64;
      return true;
    case PLAINROOT_TOOLKIT_MODEL_VALUE_F64:
      if (!std::isfinite(source.value.f64)) {
        *error = "model floating-point values must be finite";
        return false;
      }
      *output = source.value.f64;
      return true;
    default:
      *error = "model value uses an unsupported type";
      return false;
  }
}

bool same_model_key(const ModelScalar &left,
                    const ModelScalar &right) noexcept {
  return left == right;
}

}  // namespace

bool valid_utf8(std::string_view text) noexcept {
  size_t index = 0;
  while (index < text.size()) {
    const auto first = static_cast<unsigned char>(text[index]);
    if (first <= 0x7f) {
      if (first == 0) return false;
      ++index;
      continue;
    }
    uint32_t codepoint = 0;
    size_t continuation_count = 0;
    if (first >= 0xc2 && first <= 0xdf) {
      codepoint = first & 0x1fU;
      continuation_count = 1;
    } else if (first >= 0xe0 && first <= 0xef) {
      codepoint = first & 0x0fU;
      continuation_count = 2;
    } else if (first >= 0xf0 && first <= 0xf4) {
      codepoint = first & 0x07U;
      continuation_count = 3;
    } else {
      return false;
    }
    if (continuation_count > text.size() - index - 1) return false;
    for (size_t offset = 1; offset <= continuation_count; ++offset) {
      const auto next = static_cast<unsigned char>(text[index + offset]);
      if ((next & 0xc0U) != 0x80U) return false;
      codepoint = (codepoint << 6U) | (next & 0x3fU);
    }
    if ((continuation_count == 1 && codepoint < 0x80U) ||
        (continuation_count == 2 && codepoint < 0x800U) ||
        (continuation_count == 3 && codepoint < 0x10000U) ||
        (codepoint >= 0xd800U && codepoint <= 0xdfffU) ||
        codepoint > 0x10ffffU)
      return false;
    index += continuation_count + 1;
  }
  return true;
}

bool valid_identifier(std::string_view value) noexcept {
  if (value.empty() ||
      !(value.front() == '_' ||
        (value.front() >= 'A' && value.front() <= 'Z') ||
        (value.front() >= 'a' && value.front() <= 'z')))
    return false;
  for (const char character : value) {
    if (!(character == '_' || (character >= 'A' && character <= 'Z') ||
          (character >= 'a' && character <= 'z') ||
          (character >= '0' && character <= '9')))
      return false;
  }
  return true;
}

bool copy_model_collections(
    const plainroot_toolkit_model_collection_v1 *sources,
    uint32_t source_count, std::vector<ModelCollection> *output,
    std::string *error) {
  output->clear();
  if (source_count == 0) return true;
  if (sources == nullptr || source_count > kMaximumModelCollections) {
    *error = "model collections are missing or exceed their count limit";
    return false;
  }

  size_t aggregate_bytes = 0;
  output->reserve(source_count);
  for (uint32_t collection_index = 0; collection_index < source_count;
       ++collection_index) {
    const auto &source = sources[collection_index];
    constexpr size_t minimum_collection_size =
        offsetof(plainroot_toolkit_model_collection_v1, item_count) +
        sizeof(source.item_count);
    if (source.struct_size < minimum_collection_size ||
        source.name_utf8 == nullptr || source.name_length == 0 ||
        source.name_length > kMaximumBindingBytes ||
        (source.key_type != PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT &&
         source.key_type != PLAINROOT_TOOLKIT_MODEL_VALUE_I64 &&
         source.key_type != PLAINROOT_TOOLKIT_MODEL_VALUE_U64) ||
        source.field_count > kMaximumModelFields ||
        (source.field_count != 0 && source.fields == nullptr) || source.item_count > kMaximumModelItems ||
        (source.item_count != 0 && source.items == nullptr)) {
      *error = "model collection has invalid fields or exceeds its limits";
      return false;
    }
    const std::string_view name(source.name_utf8, source.name_length);
    if (!valid_identifier(name) || !valid_utf8(name) ||
        !charge_model_snapshot(&aggregate_bytes,
                               sizeof(ModelCollection) + name.size(), error) ||
        std::any_of(output->begin(), output->end(), [name](const auto &item) {
          return item.name == name;
        })) {
      *error = "model collection name is invalid, duplicated, or too large";
      return false;
    }
    output->emplace_back();
    auto &collection = output->back();
    collection.name.assign(name);
    collection.key_type = source.key_type;
    collection.fields.reserve(source.field_count);
    for (uint32_t field_index = 0; field_index < source.field_count;
         ++field_index) {
      const auto &source_field = source.fields[field_index];
      constexpr size_t minimum_field_size =
          offsetof(plainroot_toolkit_model_field_definition_v1,
                   value_type) + sizeof(source_field.value_type);
      if (source_field.struct_size < minimum_field_size ||
          source_field.name_utf8 == nullptr ||
          source_field.name_length == 0 ||
          source_field.name_length > kMaximumModelFieldNameBytes ||
          !valid_model_value_type(source_field.value_type)) {
        *error = "model field definition has invalid fields";
        return false;
      }
      const std::string_view field_name(source_field.name_utf8,
                                        source_field.name_length);
      if (!valid_identifier(field_name) || !valid_utf8(field_name) ||
          !charge_model_snapshot(&aggregate_bytes,
                                 sizeof(ModelField) + field_name.size(), error) ||
          std::any_of(collection.fields.begin(), collection.fields.end(),
                      [field_name](const auto &field) {
                        return field.name == field_name;
                      })) {
        *error = "model field name is invalid, duplicated, or too large";
        return false;
      }
      collection.fields.push_back(
          ModelField{std::string(field_name), source_field.value_type});
    }

    collection.items.reserve(source.item_count);
    for (uint32_t item_index = 0; item_index < source.item_count;
         ++item_index) {
      const auto &source_item = source.items[item_index];
      if (source_item.struct_size < sizeof(source_item) ||
          source_item.field_count != source.field_count ||
          (source_item.field_count != 0 && source_item.fields == nullptr)) {
        *error = "model item does not match its collection schema";
        return false;
      }
      if (!charge_model_snapshot(
              &aggregate_bytes,
              sizeof(ModelItem) +
                  sizeof(ModelScalar) * source_item.field_count,
              error))
        return false;
      ModelItem item;
      if (!copy_model_value(source_item.key, source.key_type,
                            kMaximumModelKeyTextBytes, &item.key,
                            &aggregate_bytes, error))
        return false;
      if (const auto *text_key = std::get_if<std::string>(&item.key);
          text_key != nullptr && text_key->empty()) {
        *error = "model item text keys must not be empty";
        return false;
      }
      if (std::any_of(collection.items.begin(), collection.items.end(),
                      [&item](const auto &existing) {
                        return same_model_key(existing.key, item.key);
                      })) {
        *error = "model collection contains a duplicate stable item key";
        return false;
      }
      item.fields.reserve(source.field_count);
      for (uint32_t field_index = 0; field_index < source.field_count;
           ++field_index) {
        ModelScalar value;
        if (!copy_model_value(source_item.fields[field_index],
                              collection.fields[field_index].value_type,
                              kMaximumModelFieldTextBytes, &value,
                              &aggregate_bytes, error))
          return false;
        item.fields.push_back(std::move(value));
      }
      collection.items.push_back(std::move(item));
    }
  }
  return true;
}

const ModelField *find_model_field(const ModelCollection *collection,
                                   std::string_view name) noexcept {
  if (collection == nullptr) return nullptr;
  const auto found = std::find_if(
      collection->fields.begin(), collection->fields.end(),
      [name](const auto &candidate) { return candidate.name == name; });
  return found == collection->fields.end() ? nullptr : &*found;
}

bool same_model_schema(const ModelCollection &left, const ModelCollection &right) {
  return left.name == right.name && left.key_type == right.key_type && left.fields == right.fields;
}

static uint32_t model_type_for_scalar(const ModelScalar &value) noexcept {
  if (std::holds_alternative<std::string>(value))
    return PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT;
  if (std::holds_alternative<bool>(value))
    return PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL;
  if (std::holds_alternative<int64_t>(value))
    return PLAINROOT_TOOLKIT_MODEL_VALUE_I64;
  if (std::holds_alternative<uint64_t>(value))
    return PLAINROOT_TOOLKIT_MODEL_VALUE_U64;
  return PLAINROOT_TOOLKIT_MODEL_VALUE_F64;
}

plainroot_toolkit_model_value_v1 model_value_view(
    const ModelScalar &value) noexcept {
  plainroot_toolkit_model_value_v1 result{};
  result.struct_size = sizeof(result);
  result.value_type = model_type_for_scalar(value);
  switch (result.value_type) {
    case PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT: {
      const auto &text = std::get<std::string>(value);
      result.value.text.data = text.data();
      result.value.text.size = static_cast<uint32_t>(text.size());
      break;
    }
    case PLAINROOT_TOOLKIT_MODEL_VALUE_BOOL:
      result.value.boolean = std::get<bool>(value) ? 1U : 0U;
      break;
    case PLAINROOT_TOOLKIT_MODEL_VALUE_I64:
      result.value.i64 = std::get<int64_t>(value);
      break;
    case PLAINROOT_TOOLKIT_MODEL_VALUE_U64:
      result.value.u64 = std::get<uint64_t>(value);
      break;
    case PLAINROOT_TOOLKIT_MODEL_VALUE_F64:
      result.value.f64 = std::get<double>(value);
      break;
    default:
      break;
  }
  return result;
}

plainroot_ui_result_v1 set_table_rows(plainroot_ui_widget *table, const ModelCollection &collection,
                                      std::span<const std::string_view> fields, std::string *error) {
  std::vector<size_t> indexes;
  indexes.reserve(fields.size());
  for (const auto name : fields) {
    const auto *field = find_model_field(&collection, name);
    if (field == nullptr || field->value_type != PLAINROOT_TOOLKIT_MODEL_VALUE_TEXT) {
      *error = "table projection refers to an unavailable text field";
      return PLAINROOT_UI_RESULT_INVALID_ARGUMENT;
    }
    indexes.push_back(static_cast<size_t>(field - collection.fields.data()));
  }
  std::vector<plainroot_ui_table_cell_v1> cells;
  cells.reserve(collection.items.size() * indexes.size());
  for (const auto &item : collection.items) {
    for (const auto index : indexes) {
      const auto &text = std::get<std::string>(item.fields[index]);
      cells.push_back({sizeof(plainroot_ui_table_cell_v1), text.data(), static_cast<uint32_t>(text.size())});
    }
  }
  const auto result = plainroot_ui_table_set_rows_v1(
      table, cells.empty() ? nullptr : cells.data(), static_cast<uint32_t>(collection.items.size()),
      static_cast<uint32_t>(fields.size()));
  if (result != PLAINROOT_UI_RESULT_OK) *error = "could not replace table rows";
  return result;
}

}  // namespace plainroot::toolkit::model

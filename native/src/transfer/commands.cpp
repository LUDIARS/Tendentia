// Domain: service-runtime
#include "transfer/commands.h"

#include "store/database.h"
#include "support/command_options.h"
#include "support/path_text.h"
#include "support/utc_time.h"
#include "transfer/bundle_file.h"
#include "transfer/data_bundle.h"

#include <lapilli/sqlite.hpp>

#include <portus/json.hpp>

#include <array>
#include <cstddef>
#include <exception>
#include <system_error>
#include <utility>
#include <vector>

namespace tendentia::transfer {
namespace {

using lapilli::sqlite::Database;
using support::CommandOptionView;
using support::Expected;

constexpr std::string_view kHashOption = "--sha256";
constexpr std::array<CommandOptionView, 1> kExportOptions{{{.name = "--output"}}};
constexpr std::array<CommandOptionView, 2> kImportOptions{
    {{.name = "--input"}, {.name = kHashOption}}};
constexpr std::array<CommandOptionView, 2> kMemoriaOptions{
    {{.name = "--memoria-db"}, {.name = "--output"}}};

// どれも要る。SHA-256 のほかはファイルの場所なので、絶対パスだけを受け付ける
Expected<std::vector<std::string>> read_paths(std::span<const std::string_view> arguments,
                                              std::span<const CommandOptionView> options) {
    Expected<std::vector<std::string>> values = support::read_options(arguments, options);
    if (!values) return values;
    for (std::size_t index = 0; index < options.size(); ++index) {
        const std::string_view name = options[index].name;
        if (name != kHashOption && !support::path_from_utf8((*values)[index]).is_absolute())
            return support::failure(std::string(name) + " must be an absolute path");
    }
    return values;
}

std::string counts_text(const BundleCounts& counts, bool has_user_clicks) {
    return std::to_string(counts.snapshots) + " snapshots, " + std::to_string(counts.items) +
           " items, " + std::to_string(counts.clicks) + " clicks, " +
           (has_user_clicks ? std::to_string(counts.user_clicks) + " user clicks, " : "") +
           std::to_string(counts.settings) + " settings";
}

Expected<BundleText> read_database(const std::filesystem::path& path) {
    lapilli::sqlite::OpenOptions options;
    options.read_only = true;
    Database database = Database::open(support::utf8_from_path(path), options);
    return write_bundle(&database, support::current_time());
}

Expected<std::string> export_data(std::span<const std::string_view> arguments,
                                  const std::filesystem::path& data_dir) {
    const auto options = read_paths(arguments, kExportOptions);
    if (!options) return support::Unexpected(options.error());
    const std::filesystem::path database = data_dir / store::kDatabaseFile;
    const Expected<BundleText> bundle = std::filesystem::exists(database)
                                            ? read_database(database)
                                            : write_bundle(nullptr, support::current_time());
    if (!bundle) return support::Unexpected(bundle.error());
    const auto sha256 = create_bundle_file(support::path_from_utf8(options->front()), bundle->text);
    if (!sha256) return support::Unexpected(sha256.error());
    return "tendentia data export: " + counts_text(bundle->counts, true) + " (sha256 " + *sha256 +
           ")\n";
}

Expected<std::string> export_from_memoria(std::span<const std::string_view> arguments) {
    const auto options = read_paths(arguments, kMemoriaOptions);
    if (!options) return support::Unexpected(options.error());
    const Expected<BundleText> bundle = read_database(support::path_from_utf8(options->front()));
    if (!bundle) return support::Unexpected(bundle.error());
    // 取り込めないファイルを作らないように、読む側と同じ検査を通す
    if (const auto readable = read_bundle(portus::Json::parse(bundle->text)); !readable)
        return support::Unexpected(readable.error());
    const auto sha256 = create_bundle_file(support::path_from_utf8(options->back()), bundle->text);
    if (!sha256) return support::Unexpected(sha256.error());
    return "memoria → tendentia: " + counts_text(bundle->counts, false) + "\nsha256 " + *sha256 +
           "\n";
}

void remove_database(const std::filesystem::path& path) {
    for (const char* suffix : {"", "-wal", "-shm"}) {
        std::filesystem::path file = path;
        file += suffix;
        std::error_code ignored; // もとの失敗のほうを伝える
        std::filesystem::remove(file, ignored);
    }
}

Expected<BundleCounts> import_into(const std::filesystem::path& data_dir,
                                   const DataBundle& bundle) {
    Database database = store::open_database(data_dir);
    return import_bundle(database, bundle);
}

Expected<std::string> import_data(std::span<const std::string_view> arguments,
                                  const std::filesystem::path& data_dir) {
    const auto options = read_paths(arguments, kImportOptions);
    if (!options) return support::Unexpected(options.error());
    const auto bundle =
        read_verified_bundle(support::path_from_utf8(options->front()), options->back());
    if (!bundle) return support::Unexpected(bundle.error());

    const std::filesystem::path database = data_dir / store::kDatabaseFile;
    const bool is_new = !std::filesystem::exists(database);
    try {
        const Expected<BundleCounts> counts = import_into(data_dir, *bundle);
        if (counts) return "tendentia data import: " + counts_text(*counts, true) + "\n";
        if (is_new) remove_database(database);
        return support::Unexpected(counts.error());
    } catch (...) {
        if (is_new) remove_database(database);
        throw;
    }
}

} // namespace

bool is_transfer_command(std::string_view name) {
    return name == "data-export" || name == "data-import" || name == "memoria-export";
}

Expected<std::string> run_transfer_command(std::string_view name,
                                           std::span<const std::string_view> arguments,
                                           const std::filesystem::path& data_dir) {
    if (name == "data-export") return export_data(arguments, data_dir);
    if (name == "data-import") return import_data(arguments, data_dir);
    if (name == "memoria-export") return export_from_memoria(arguments);
    return support::failure("unknown command: " + std::string(name));
}

} // namespace tendentia::transfer

// SPDX-FileCopyrightText: 2024-2026 Josh Isaacson
//
// SPDX-License-Identifier: GPL-3.0-only

#include "Arxiv/Config.hh"

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <unistd.h>
#include <vector>

using Arxiv::Config;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

namespace {

// RAII wrapper: creates a uniquely-named temp file, deletes on scope exit.
// Uses PID + atomic counter so parallel ctest -jN runs never share a path.
struct TempConfig {
    std::string path;
    TempConfig() {
        static std::atomic<int> counter{0};
        path = (std::filesystem::temp_directory_path() /
                ("arxiv_test_config_" + std::to_string(::getpid()) + "_" +
                 std::to_string(counter++) + ".yml"))
                   .string();
    }
    ~TempConfig() { std::filesystem::remove(path); }
};

} // namespace

// ---------------------------------------------------------------------------
// Config round-trip: auto_refresh_minutes
// ---------------------------------------------------------------------------

TEST_CASE("Config: auto_refresh_minutes is saved and reloaded", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"cs.AI"});
    cfg.set_download_dir("/tmp");
    cfg.set_auto_refresh_minutes(30);
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_auto_refresh_minutes() == 30);
}

TEST_CASE("Config: auto_refresh_minutes defaults to 0 when absent from file", "[config]") {
    TempConfig tmp;

    // Write a minimal config without auto_refresh_minutes
    {
        std::ofstream f(tmp.path);
        f << "article_settings:\n"
          << "  download_dir: /tmp\n"
          << "  topics: [cs.AI]\n";
    }

    Config loaded(tmp.path);
    REQUIRE(loaded.get_auto_refresh_minutes() == 0);
}

// ---------------------------------------------------------------------------
// Config round-trip: recommend_threshold and retrain_interval
// ---------------------------------------------------------------------------

TEST_CASE("Config: recommend_threshold round-trips through save/load", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.set_recommend_threshold(4.2f);
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE_THAT(static_cast<double>(loaded.get_recommend_threshold()),
                 Catch::Matchers::WithinRel(4.2, 0.001));
}

TEST_CASE("Config: retrain_interval round-trips through save/load", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.set_retrain_interval(10);
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_retrain_interval() == 10);
}

// ---------------------------------------------------------------------------
// Config round-trip: obsidian_vault
// ---------------------------------------------------------------------------

TEST_CASE("Config: obsidian_vault round-trips through save/load", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.set_obsidian_vault("/home/user/vault");
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_obsidian_vault() == "/home/user/vault");
}

TEST_CASE("Config: empty obsidian_vault is not written and loads as empty", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.set_obsidian_vault("");
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_obsidian_vault().empty());
}

// ---------------------------------------------------------------------------
// Config: keywords_file (interest keywords for ranking; shared with other tools)
// ---------------------------------------------------------------------------

TEST_CASE("Config: keywords_file is read from the YAML", "[config]") {
    TempConfig tmp;
    {
        std::ofstream out(tmp.path);
        out << "article_settings:\n"
               "  download_dir: /tmp\n"
               "  topics:\n"
               "    - hep-ph\n"
               "keywords_file: /home/user/vault/Utility/arxiv/keywords.txt\n";
    }
    Config loaded(tmp.path);
    REQUIRE(loaded.get_keywords_file() == "/home/user/vault/Utility/arxiv/keywords.txt");
}

TEST_CASE("Config: keywords_file round-trips through save/load", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.set_keywords_file("/tmp/keywords.txt");
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_keywords_file() == "/tmp/keywords.txt");
}

TEST_CASE("Config: empty keywords_file is not written and loads as empty", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.save_to_file(tmp.path);

    std::ifstream in(tmp.path);
    std::string yaml((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(yaml.find("keywords_file") == std::string::npos);
    REQUIRE(Config(tmp.path).get_keywords_file().empty());
}

// ---------------------------------------------------------------------------
// Config: obsidian_download_pdfs (off by default; PDFs stay on arXiv)
// ---------------------------------------------------------------------------

TEST_CASE("Config: obsidian_download_pdfs defaults to false", "[config]") {
    Config cfg;
    REQUIRE_FALSE(cfg.get_obsidian_download_pdfs());
}

TEST_CASE("Config: obsidian_download_pdfs round-trips through save/load", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.set_download_dir("/tmp");
    cfg.set_obsidian_download_pdfs(true);
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_obsidian_download_pdfs());
}

TEST_CASE("Config: config file without obsidian_download_pdfs loads as false", "[config]") {
    TempConfig tmp;
    {
        std::ofstream f(tmp.path);
        f << "article_settings:\n"
             "  download_dir: /tmp\n"
             "  topics:\n"
             "    - hep-ph\n"
             "obsidian_vault: /tmp/vault\n";
    }

    Config loaded(tmp.path);
    REQUIRE_FALSE(loaded.get_obsidian_download_pdfs());
}

// ---------------------------------------------------------------------------
// Config round-trip: topics and download_dir
// ---------------------------------------------------------------------------

TEST_CASE("Config: topics round-trip through save/load", "[config]") {
    TempConfig tmp;

    Config cfg;
    cfg.set_topics({"hep-ph", "cs.LG", "quant-ph"});
    cfg.set_download_dir("/tmp/papers");
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_topics() == std::vector<std::string>{"hep-ph", "cs.LG", "quant-ph"});
    REQUIRE(loaded.get_download_dir() == "/tmp/papers");
}

// ---------------------------------------------------------------------------
// Config: max_article_age_days
// ---------------------------------------------------------------------------

TEST_CASE("Config: max_article_age_days defaults to 0", "[config]") {
    TempConfig tmp;
    Config cfg;
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_max_article_age_days() == 0);
}

TEST_CASE("Config: max_article_age_days round-trips through save/load", "[config]") {
    TempConfig tmp;
    Config cfg;
    cfg.set_max_article_age_days(30);
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_max_article_age_days() == 30);
}

TEST_CASE("Config: article_columns defaults to title and date", "[config]") {
    Config cfg;
    auto cols = cfg.get_article_columns();
    REQUIRE_FALSE(cols.empty());
    // title must always be present in defaults
    bool has_title = std::find(cols.begin(), cols.end(), "title") != cols.end();
    REQUIRE(has_title);
}

TEST_CASE("Config: article_columns round-trips through save/load", "[config]") {
    TempConfig tmp;
    Config cfg;
    cfg.set_article_columns({"title", "authors", "date", "category"});
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_article_columns() ==
            std::vector<std::string>{"title", "authors", "date", "category"});
}

TEST_CASE("Config: article_columns absent from file gives default", "[config]") {
    TempConfig tmp;
    // Write a minimal config that omits article_columns entirely
    std::ofstream f(tmp.path);
    f << "article_settings:\n  download_dir: /tmp\n  topics:\n    - cs.AI\n";
    f.close();

    Config loaded(tmp.path);
    auto cols = loaded.get_article_columns();
    REQUIRE_FALSE(cols.empty());
    bool has_title = std::find(cols.begin(), cols.end(), "title") != cols.end();
    REQUIRE(has_title);
}

// ---------------------------------------------------------------------------
// Regressions found in code review — each fails until the bug is fixed.
// A hand-edited config with a bad value must not crash the app at startup;
// the bad key falls back to its default.
// ---------------------------------------------------------------------------

TEST_CASE("Config regression: a wrongly typed value falls back to its default",
          "[config][regression]") {
    TempConfig tmp;
    {
        std::ofstream f(tmp.path);
        f << "article_settings:\n"
          << "  download_dir: /tmp\n"
          << "  topics: [cs.AI]\n"
          << "retrain_interval: five\n";
    }

    std::optional<Config> loaded;
    REQUIRE_NOTHROW(loaded.emplace(tmp.path));
    REQUIRE(loaded->get_retrain_interval() == 5);
}

TEST_CASE("Config regression: article_settings without download_dir loads",
          "[config][regression]") {
    TempConfig tmp;
    {
        std::ofstream f(tmp.path);
        f << "article_settings:\n"
          << "  topics: [cs.AI]\n";
    }

    std::optional<Config> loaded;
    REQUIRE_NOTHROW(loaded.emplace(tmp.path));
    REQUIRE(loaded->get_topics() == std::vector<std::string>{"cs.AI"});
}

TEST_CASE("Config regression: out-of-range numbers fall back to their defaults",
          "[config][regression]") {
    TempConfig tmp;
    {
        std::ofstream f(tmp.path);
        f << "article_settings:\n"
          << "  download_dir: /tmp\n"
          << "  topics: [cs.AI]\n"
          << "retrain_interval: 0\n"
          << "undo_buffer_size: -1\n";
    }

    std::optional<Config> loaded;
    REQUIRE_NOTHROW(loaded.emplace(tmp.path));

    SECTION("retrain_interval must be positive") { REQUIRE(loaded->get_retrain_interval() == 5); }
    SECTION("undo_buffer_size must not wrap around") {
        REQUIRE(loaded->get_undo_buffer_size() == 10);
    }
}

TEST_CASE("Config: theme and colour overrides round-trip", "[config][theme]") {
    TempConfig tmp;
    Config cfg;
    REQUIRE(cfg.get_theme() == "frappe"); // default: the original palette
    cfg.set_theme("latte");
    cfg.set_theme_colors({{"primary", "#112233"}});
    cfg.save_to_file(tmp.path);

    Config loaded(tmp.path);
    REQUIRE(loaded.get_theme() == "latte");
    REQUIRE(loaded.get_theme_colors().at("primary") == "#112233");
}

// ---------------------------------------------------------------------------
// Bad config: every rejected value is reported (the TUI shows them in a
// pop-up) and the default is used instead.
// ---------------------------------------------------------------------------

TEST_CASE("Config: rejected values are reported as warnings", "[config][warnings]") {
    TempConfig tmp;
    {
        std::ofstream f(tmp.path);
        f << "article_settings:\n"
          << "  download_dir: /tmp\n"
          << "  topics: [cs.AI]\n"
          << "retrain_interval: five\n"
          << "scroll_margin: -4\n";
    }
    Config loaded(tmp.path);
    const auto& warnings = loaded.get_warnings();

    REQUIRE(warnings.size() == 2);
    REQUIRE_THAT(warnings[0], Catch::Matchers::ContainsSubstring("retrain_interval"));
    REQUIRE_THAT(warnings[1], Catch::Matchers::ContainsSubstring("scroll_margin"));
    REQUIRE(loaded.get_retrain_interval() == 5);
    REQUIRE(loaded.get_scroll_margin() == 3);
}

TEST_CASE("Config: a valid file produces no warnings", "[config][warnings]") {
    TempConfig tmp;
    Config cfg;
    cfg.set_topics({"hep-ph"});
    cfg.save_to_file(tmp.path);
    REQUIRE(Config(tmp.path).get_warnings().empty());
}

TEST_CASE("Config: an unparseable file loads the defaults with a warning", "[config][warnings]") {
    TempConfig tmp;
    {
        std::ofstream f(tmp.path);
        f << "article_settings: [unclosed\n  topics: {\n";
    }
    std::optional<Config> loaded;
    REQUIRE_NOTHROW(loaded.emplace(tmp.path));
    REQUIRE(loaded->get_topics() ==
            std::vector<std::string>{"hep-ph", "hep-ex", "hep-lat", "hep-th"});
    REQUIRE(loaded->get_warnings().size() == 1);
    REQUIRE_THAT(loaded->get_warnings()[0], Catch::Matchers::ContainsSubstring("defaults"));
}

TEST_CASE("Config: export_dir", "[config]") {
    TempConfig tmp;

    SECTION("defaults to empty") { REQUIRE(Config{}.get_export_dir().empty()); }
    SECTION("round-trips through save/load") {
        Config cfg;
        cfg.set_topics({"hep-ph"});
        cfg.set_download_dir("/tmp");
        cfg.set_export_dir("/tmp/arxiv-exports");
        cfg.save_to_file(tmp.path);
        REQUIRE(Config(tmp.path).get_export_dir() == "/tmp/arxiv-exports");
    }
}

TEST_CASE("Config regression: valid YAML of the wrong shape loads the defaults",
          "[config][warnings][regression]") {
    // A file that parses but is not a map (or has a non-map where a map
    // belongs) threw YAML::BadSubscript and aborted startup.
    const std::string yaml = GENERATE(std::string("foo\n"),
                                      std::string("- a\n- b\n"),
                                      std::string("article_settings: foo\n"),
                                      std::string("key_mappings:\n  - next\n  - [j, k]\n"));
    CAPTURE(yaml);
    TempConfig tmp;
    std::ofstream(tmp.path) << yaml;

    std::optional<Config> loaded;
    REQUIRE_NOTHROW(loaded.emplace(tmp.path));
    REQUIRE(loaded->get_topics() ==
            std::vector<std::string>{"hep-ph", "hep-ex", "hep-lat", "hep-th"});
    REQUIRE_FALSE(loaded->get_warnings().empty());
}

TEST_CASE("Config regression: an empty key_mappings list survives save and load",
          "[config][regression]") {
    // Found by fuzz_config: an empty list was saved as "key_mappings: ~",
    // which the next load read as "no list" and filled with the defaults.
    TempConfig tmp;
    std::ofstream(tmp.path) << "key_mappings: []\n";
    Config cfg(tmp.path);
    REQUIRE(cfg.get_key_mappings().empty());

    TempConfig saved;
    REQUIRE(cfg.save_to_file(saved.path));
    Config again(saved.path);

    REQUIRE(again.get_key_mappings().empty());
}

TEST_CASE("Config regression: a path with control characters is refused",
          "[config][warnings][regression]") {
    // Found by fuzz_config: the "\x17" made yaml-cpp quote the value on save,
    // and its emitter writes the U+FFFF in a quoted string as U+FFFD (see the
    // noncharacter test below), so the value did not survive save and load.
    // No real path holds control characters.
    const std::string key = GENERATE(
        std::string("obsidian_vault"), std::string("export_dir"), std::string("keywords_file"));
    CAPTURE(key);
    TempConfig tmp;
    std::ofstream(tmp.path) << "article_settings:\n  download_dir: \"/tmp/a\\x17\xEF\xBF\xBF\"\n"
                            << key << ": \"/tmp/b\\x08c\"\n";

    Config cfg(tmp.path);

    SECTION("download_dir keeps the default") { REQUIRE(cfg.get_download_dir().empty()); }
    SECTION("the other path keeps the default") {
        const std::string& value = key == "obsidian_vault" ? cfg.get_obsidian_vault()
                                   : key == "export_dir"   ? cfg.get_export_dir()
                                                           : cfg.get_keywords_file();
        REQUIRE(value.empty());
    }
    SECTION("it is reported") { REQUIRE(cfg.get_warnings().size() == 2); }
}

TEST_CASE("Config: a path with non-ASCII characters is kept", "[config]") {
    TempConfig tmp;
    std::ofstream(tmp.path) << "article_settings:\n  download_dir: /tmp/Papiere/Übersicht\n";
    Config cfg(tmp.path);
    REQUIRE(cfg.get_download_dir() == "/tmp/Papiere/Übersicht");
    REQUIRE(cfg.get_warnings().empty());
}

TEST_CASE("Config regression: a topic with control characters is refused",
          "[config][warnings][regression]") {
    // Found by fuzz_config: the same round trip as for paths ("\x17" forces
    // quoting, U+FFFF is then written as U+FFFD). No arXiv category has them.
    TempConfig tmp;
    std::ofstream(tmp.path) << "article_settings:\n  topics:\n    - hep-ph\n"
                            << "    - \"a\\x17\xEF\xBF\xBF"
                               "b\"\n";

    Config cfg(tmp.path);

    SECTION("the topics keep the default") {
        REQUIRE(cfg.get_topics() ==
                std::vector<std::string>{"hep-ph", "hep-ex", "hep-lat", "hep-th"});
    }
    SECTION("it is reported") { REQUIRE(cfg.get_warnings().size() == 1); }
}

TEST_CASE("Config regression: other string settings with control characters are refused",
          "[config][warnings][regression]") {
    // Same round trip as for paths and topics: such a value does not survive
    // save and load. No theme, backend, column, colour or key has
    // control characters (key bindings only match printable characters).
    const std::string bad = "\"a\\x17\xEF\xBF\xBF"
                            "b\"";
    TempConfig tmp;

    SECTION("clipboard_backend keeps the default") {
        std::ofstream(tmp.path) << "clipboard_backend: " << bad << "\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_clipboard_backend().empty());
        REQUIRE(cfg.get_warnings().size() == 1);
    }
    SECTION("theme keeps the default") {
        std::ofstream(tmp.path) << "theme: " << bad << "\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_theme() == "frappe");
        REQUIRE(cfg.get_warnings().size() == 1);
    }
    SECTION("theme_colors with a bad value keeps the default") {
        std::ofstream(tmp.path) << "theme_colors:\n  accent: " << bad << "\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_theme_colors().empty());
        REQUIRE(cfg.get_warnings().size() == 1);
    }
    SECTION("theme_colors with a bad name keeps the default") {
        std::ofstream(tmp.path) << "theme_colors:\n  " << bad << ": \"#ffffff\"\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_theme_colors().empty());
        REQUIRE(cfg.get_warnings().size() == 1);
    }
    SECTION("article_columns keeps the default") {
        std::ofstream(tmp.path) << "article_columns:\n  - title\n  - " << bad << "\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_article_columns() == Config().get_article_columns());
        REQUIRE(cfg.get_warnings().size() == 1);
    }
    SECTION("a key mapping with a bad key is skipped") {
        std::ofstream(tmp.path) << "key_mappings:\n  - action: next\n    key: j\n"
                                << "  - action: previous\n    key: " << bad << "\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_key_mappings().size() == 1);
        REQUIRE(cfg.get_warnings().size() == 1);
    }
    SECTION("a key mapping with a bad action is skipped") {
        std::ofstream(tmp.path) << "key_mappings:\n  - action: next\n    key: j\n"
                                << "  - action: " << bad << "\n    key: k\n";
        Config cfg(tmp.path);
        REQUIRE(cfg.get_key_mappings().size() == 1);
        REQUIRE(cfg.get_warnings().size() == 1);
    }
}

TEST_CASE("Config regression: a setting with a Unicode noncharacter is refused",
          "[config][warnings][regression]") {
    // Found by fuzz_config: yaml-cpp's emitter writes every noncharacter
    // (U+FDD0-U+FDEF, U+xxFFFE/U+xxFFFF) in a quoted string as U+FFFD, so
    // "a&<U+FFFF>b" (quoted because of the '&') changed on save. No control
    // character is involved.
    const std::string value = GENERATE(std::string("a&\xEF\xBF\xBF"
                                                   "b"),                   // U+FFFF
                                       std::string("a&\xEF\xBF\xBE"),      // U+FFFE
                                       std::string("a&\xEF\xB7\x90"),      // U+FDD0
                                       std::string("a&\xEF\xB7\xAF"),      // U+FDEF
                                       std::string("a&\xF0\x9F\xBF\xBE"),  // U+1FFFE
                                       std::string("a&\xF4\x8F\xBF\xBF")); // U+10FFFF
    CAPTURE(value);
    TempConfig tmp;
    std::ofstream(tmp.path) << "key_mappings:\n  - action: next\n    key: j\n"
                            << "  - action: previous\n    key: \"" << value << "\"\n";

    Config cfg(tmp.path);

    SECTION("the key mapping is skipped") { REQUIRE(cfg.get_key_mappings().size() == 1); }
    SECTION("it is reported") { REQUIRE(cfg.get_warnings().size() == 1); }
}

TEST_CASE("Config: characters next to the noncharacters are kept", "[config]") {
    // U+FDCF, U+FDF0, U+FFFD and U+1F600 are ordinary characters.
    TempConfig tmp;
    std::ofstream(tmp.path)
        << "theme: \"a&\xEF\xB7\x8F\xEF\xB7\xB0\xEF\xBF\xBD\xF0\x9F\x98\x80\"\n";
    Config cfg(tmp.path);
    REQUIRE(cfg.get_theme() == "a&\xEF\xB7\x8F\xEF\xB7\xB0\xEF\xBF\xBD\xF0\x9F\x98\x80");
    REQUIRE(cfg.get_warnings().empty());
}

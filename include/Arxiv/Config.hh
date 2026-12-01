// SPDX-FileCopyrightText: 2024-2026 Josh Isaacson
//
// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include <yaml-cpp/yaml.h>
#pragma GCC diagnostic pop

namespace Arxiv {

class Config {
  public:
    struct KeyMapping {
        std::string action;
        std::string key;
    };

    struct ArticleSettings {
        std::string download_dir;
        std::vector<std::string> topics;
    };

    Config() = default;
    explicit Config(const std::string& config_file);

    // Getters
    const std::string& get_download_dir() const { return article_settings_.download_dir; }
    const std::vector<std::string>& get_topics() const { return article_settings_.topics; }
    const std::vector<KeyMapping>& get_key_mappings() const { return key_mappings_; }
    float get_recommend_threshold() const { return recommend_threshold_; }
    int get_retrain_interval() const { return retrain_interval_; }
    const std::string& get_db_file() const { return db_file_; }
    const std::string& get_keywords_file() const { return keywords_file_; }
    const std::string& get_ranker_file() const { return ranker_file_; }
    const std::string& get_obsidian_vault() const { return obsidian_vault_; }
    /// Where exports started from the TUI (BibTeX fallback, digest, project
    /// exports) are written. main.cc defaults it to <data_dir>/exports.
    const std::string& get_export_dir() const { return export_dir_; }
    bool get_obsidian_download_pdfs() const { return obsidian_download_pdfs_; }
    const std::string& get_clipboard_backend() const { return clipboard_backend_; }
    const std::string& get_theme() const { return theme_; }
    // Problems found while loading (bad values, unparseable file). Each
    // affected setting keeps its default.
    const std::vector<std::string>& get_warnings() const { return warnings_; }
    const std::map<std::string, std::string>& get_theme_colors() const { return theme_colors_; }
    int get_auto_refresh_minutes() const { return auto_refresh_minutes_; }
    int get_scroll_margin() const { return scroll_margin_; }
    int get_max_article_age_days() const { return max_article_age_days_; }
    std::size_t get_undo_buffer_size() const { return undo_buffer_size_; }
    const std::vector<std::string>& get_article_columns() const { return article_columns_; }

    // Setters
    void set_download_dir(const std::string& dir) { article_settings_.download_dir = dir; }
    void set_topics(const std::vector<std::string>& topics) { article_settings_.topics = topics; }
    void set_key_mappings(const std::vector<KeyMapping>& mappings) { key_mappings_ = mappings; }
    // What config.yml accepts for these settings; Settings uses the same rules.
    static bool ValidRecommendThreshold(float t) { return t >= 1.0f && t <= 5.0f; }
    static bool ValidRetrainInterval(int n) { return n > 0; }
    static bool ValidNonNegative(int n) { return n >= 0; }
    /// Every string setting: no ASCII control characters and no Unicode
    /// noncharacters (U+FDD0-U+FDEF, U+xxFFFE/U+xxFFFF). yaml-cpp's emitter
    /// writes a noncharacter in a quoted string as U+FFFD, so such a value
    /// changes on save; no path, topic, theme, colour, column or key binding
    /// has either.
    static bool ValidText(const std::string& text) {
        auto byte = [&](std::size_t i) {
            return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u;
        };
        for (std::size_t i = 0; i < text.size(); ++i) {
            const unsigned c = byte(i);
            if (c < 0x20 || c == 0x7F)
                return false;
            // U+FDD0-U+FDEF: EF B7 90-AF.  U+FFFE/U+FFFF: EF BF BE/BF.
            if (c == 0xEF && byte(i + 1) == 0xB7 && byte(i + 2) >= 0x90 && byte(i + 2) <= 0xAF)
                return false;
            if (c == 0xEF && byte(i + 1) == 0xBF && (byte(i + 2) & 0xFE) == 0xBE)
                return false;
            // U+nFFFE/U+nFFFF, planes 1-16: F0-F4, xF (low nibble F), BF, BE/BF.
            if (c >= 0xF0 && c <= 0xF4 && (byte(i + 1) & 0x0F) == 0x0F && byte(i + 2) == 0xBF &&
                (byte(i + 3) & 0xFE) == 0xBE)
                return false;
        }
        return true;
    }
    static bool ValidPath(const std::string& path) { return ValidText(path); }
    static bool ValidTopics(const std::vector<std::string>& topics) {
        return std::all_of(topics.begin(), topics.end(), ValidText);
    }

    void set_recommend_threshold(float t) { recommend_threshold_ = t; }
    void set_retrain_interval(int n) { retrain_interval_ = n; }
    void set_db_file(const std::string& path) { db_file_ = path; }
    void set_keywords_file(const std::string& path) { keywords_file_ = path; }
    void set_ranker_file(const std::string& path) { ranker_file_ = path; }
    void set_obsidian_vault(const std::string& path) { obsidian_vault_ = path; }
    void set_export_dir(const std::string& path) { export_dir_ = path; }
    void set_obsidian_download_pdfs(bool on) { obsidian_download_pdfs_ = on; }
    void set_clipboard_backend(const std::string& b) { clipboard_backend_ = b; }
    void set_theme(const std::string& t) { theme_ = t; }
    void set_theme_colors(const std::map<std::string, std::string>& c) { theme_colors_ = c; }
    void set_auto_refresh_minutes(int m) { auto_refresh_minutes_ = m; }
    void set_scroll_margin(int n) { scroll_margin_ = n; }
    void set_max_article_age_days(int n) { max_article_age_days_ = n; }
    void set_undo_buffer_size(std::size_t n) { undo_buffer_size_ = n; }
    void set_article_columns(const std::vector<std::string>& cols) { article_columns_ = cols; }

    // Save/Load configuration
    /// Write the config atomically (see WriteFileAtomically). False if it
    /// could not be written; the previous file is then unchanged.
    bool save_to_file(const std::string& config_file) const;
    void load_from_file(const std::string& config_file);

  private:
    ArticleSettings article_settings_;
    std::vector<KeyMapping> key_mappings_;
    float recommend_threshold_{3.5f};
    int retrain_interval_{5};
    std::string db_file_{"articles.db"};
    std::string keywords_file_;
    std::string ranker_file_; // empty: no model file (main.cc sets one)
    std::string obsidian_vault_;
    std::string export_dir_;
    bool obsidian_download_pdfs_{false}; // false: notes link to the PDF on arXiv instead
    int auto_refresh_minutes_{0};
    int scroll_margin_{3};
    int max_article_age_days_{0};
    std::size_t undo_buffer_size_{10};
    std::string clipboard_backend_;
    std::vector<std::string> warnings_;
    void apply_defaults();
    std::string theme_{"frappe"};                     // colour preset
    std::map<std::string, std::string> theme_colors_; // per-colour "#rrggbb" overrides
    std::vector<std::string> article_columns_{"title", "date"};
};

} // namespace Arxiv

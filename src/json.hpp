/*
 * RadioPS5 - minimal streaming JSON reader for arrays of flat objects
 * (radio-browser.info responses). Nested values are skipped.
 * Copyright (C) 2026 Richie133
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#pragma once

namespace rps
{

class JsonReader
{
  public:
    explicit JsonReader(const char *text) noexcept : p_(text)
    {
    }
    // Positions at the first element of a top-level array. False if not an array.
    bool begin_array() noexcept;
    // Advances to the next object in the array; false at the end.
    bool next_object() noexcept;
    // Reads the next key/value pair of the current object. Values are
    // rendered to text (strings decoded to UTF-8, numbers/bools verbatim,
    // nested containers as empty). Returns false at the object's end.
    bool next_field(char *key, int key_cap, char *value, int value_cap) noexcept;

  private:
    void ws() noexcept;
    bool read_string(char *out, int cap) noexcept;
    void skip_value() noexcept;
    const char *p_;
    bool in_object_ = false;
};

} // namespace rps

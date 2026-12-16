// What a Page has of the caller's own copies of its Machine's font files.

#ifndef MITTO_FONTS_FONT_COPIES_H_
#define MITTO_FONTS_FONT_COPIES_H_

#include <stdint.h>

#include <map>
#include <optional>

#include "base/functional/callback.h"
#include "base/memory/ref_counted.h"
#include "mitto/fonts/font_files.h"

namespace mitto::fonts {

class FontTable;

class FontCopies : public base::RefCounted<FontCopies> {
 public:
  // Gives the tables of a face from the caller's copy of its file, or nullopt
  // if the caller has none.
  using ReadTables =
      base::RepeatingCallback<std::optional<FontTables>(const FaceFile&)>;

  explicit FontCopies(ReadTables read_tables);

  FontCopies(const FontCopies&) = delete;
  FontCopies& operator=(const FontCopies&) = delete;

  // The tables for a face of `table`, or null. Each is asked for once, and the
  // named instances of a variable font share their face's. They live as long as
  // this does.
  const FontTables* GetTables(const FontTable& table, uint32_t face);

 private:
  friend class base::RefCounted<FontCopies>;

  ~FontCopies();

  const ReadTables read_tables_;
  std::map<uint32_t, std::optional<FontTables>> tables_;
};

}  // namespace mitto::fonts

#endif  // MITTO_FONTS_FONT_COPIES_H_

// The caller's own copies of Windows' font files, which a Session reads for its
// Pages, so that a Page process opens no file. A copy counts only while it is
// Windows' file byte for byte. The library writes nothing of them, and says
// nothing of a file that it leaves out.

#ifndef MITTO_WINDOWS_FONTS_H_
#define MITTO_WINDOWS_FONTS_H_

#include <stdint.h>

#include <array>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/files/file_path.h"
#include "base/functional/callback.h"
#include "base/memory/ref_counted.h"
#include "base/memory/scoped_refptr.h"
#include "base/memory/weak_ptr.h"
#include "mitto/fonts/font_files.h"
#include "mitto/fonts/windows_font_files.h"

namespace mitto {

class WindowsFonts {
 public:
  // Takes the frame of the answer for a face, as EncodeFontTables() writes it.
  using AnswerCallback = base::OnceCallback<void(const std::string& frame)>;

  // Lists the files of `folder`, for which it blocks, and reads none. Null if
  // none is as large as one of Windows' font files. Any thread may call it, and
  // what it gives belongs to the network thread.
  static std::unique_ptr<WindowsFonts> Open(const base::FilePath& folder);

  // Whether a Machine has the face, by the list of Windows' font files.
  static bool IsWindowsFace(const fonts::FaceFile& face);

  WindowsFonts(const WindowsFonts&) = delete;
  WindowsFonts& operator=(const WindowsFonts&) = delete;

  ~WindowsFonts();

  // Gives the tables of a face that IsWindowsFace(), or that there is no copy.
  // It reads a file once, on another thread, when it is first asked for one of
  // its faces, and answers for all of them by what the file was then: some hold
  // several and are too large to take their SHA-256 again for each.
  void GetTables(const fonts::FaceFile& face, AnswerCallback callback);

 private:
  using Folder = base::RefCountedData<const fonts::FontFolder>;

  // What has come of a file, and who waits for which of its faces until then.
  struct Answers {
    Answers();
    ~Answers();

    // By the faces' places in the file, or empty before it is read.
    std::vector<std::string> frames;
    std::vector<std::pair<uint32_t, AnswerCallback>> waiting;
  };

  explicit WindowsFonts(scoped_refptr<Folder> folder);

  static std::vector<std::string> Read(scoped_refptr<Folder> folder,
                                       const fonts::WindowsFontFile& file);
  void OnRead(const fonts::WindowsFontFile& file,
              std::vector<std::string> frames);

  // The threads that read it hold it too.
  const scoped_refptr<Folder> folder_;
  // By the files' SHA-256.
  std::map<std::array<uint8_t, 32>, Answers> answers_;
  base::WeakPtrFactory<WindowsFonts> weak_factory_{this};
};

}  // namespace mitto

#endif  // MITTO_WINDOWS_FONTS_H_

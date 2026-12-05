// The XMLHttpRequest Standard's FormData: a list of entries, each a name and
// a string or a File, as Blink's FormData keeps them. A Blob that goes in
// becomes a File named "blob", or the name given, of the same bytes. Its
// body is multipart/form-data, as Blink's EncodeMultiPartFormData() writes
// it. `new FormData(form, submitter)` takes the entry list that the form
// constructs (html_form_element.h), in UTF-8, the encoding that a hidden
// input named _charset_ gives.
//
// Upstream: third_party/blink/renderer/core/html/forms/form_data.h
// Upstream: third_party/blink/renderer/core/html/forms/form_data.cc

#ifndef MITTO_DOM_FORM_DATA_H_
#define MITTO_DOM_FORM_DATA_H_

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mitto/bindings/pair_iterable.h"
#include "mitto/bindings/script_wrappable.h"
#include "mitto/dom/form_data_encoder.h"
#include "mitto/dom/heap_vector.h"
#include "v8/include/cppgc/garbage-collected.h"
#include "v8/include/cppgc/member.h"
#include "v8/include/cppgc/visitor.h"
#include "v8/include/v8-local-handle.h"

namespace v8 {
class Value;
}  // namespace v8

namespace mitto {

namespace bindings {
class ExceptionState;
}  // namespace bindings

class Blob;
class File;
class HTMLElement;
class HTMLFormElement;

class FormData final : public bindings::ScriptWrappable {
 public:
  // One entry: a name and a string, or a name and a File, with the file name
  // that append() or set() took, if any.
  class Entry final : public cppgc::GarbageCollected<Entry> {
   public:
    Entry(std::u16string name, std::u16string value);
    Entry(std::u16string name,
          Blob* blob,
          std::optional<std::u16string> filename);
    ~Entry();

    const std::u16string& name() const { return name_; }
    const std::u16string& value() const { return value_; }
    File* file() const { return file_.Get(); }
    const std::optional<std::u16string>& filename() const { return filename_; }
    bool IsFile() const { return file_; }

    void Trace(cppgc::Visitor* visitor) const;

   private:
    const std::u16string name_;
    const std::u16string value_;
    const cppgc::Member<File> file_;
    const std::optional<std::u16string> filename_;
  };

  // A body of multipart/form-data, and whether it holds a file's bytes, which
  // Blink reads as a blob.
  struct MultipartBody {
    MultipartBody();
    MultipartBody(MultipartBody&&);
    MultipartBody& operator=(MultipartBody&&);
    ~MultipartBody();

    std::string boundary;
    std::string bytes;
    bool has_files = false;

    // "multipart/form-data; boundary=" and the boundary.
    std::string ContentType() const;
  };

  // `new FormData(form, submitter)`, as Blink's Create() checks its
  // arguments: a submitter must be a submit button whose form owner is the
  // form, and the form must not be constructing its entry list already. It
  // holds the entries of the list, apart from the FormData that the formdata
  // event gave.
  static FormData* Create(const std::optional<HTMLFormElement*>& form,
                          HTMLElement* submitter,
                          bindings::ExceptionState& exception_state);
  static FormData* Create();
  // A copy of `other`'s entries, as Blink's copy constructor makes for
  // ElementInternals' setFormValue().
  static FormData* CreateCopy(const FormData& other);
  // The one a Known Gap gives, such as a FormDataEvent's: empty.
  static bindings::ScriptWrappable* CreateForKnownGap(
      const bindings::WrapperTypeInfo& info);

  FormData();
  ~FormData() override;

  const bindings::WrapperTypeInfo* GetWrapperTypeInfo() const override;
  void Trace(cppgc::Visitor* visitor) const override;

  // The members of the interface.
  void Append(const std::u16string& name, const std::u16string& value);
  void Append(const std::u16string& name,
              Blob* blob,
              const std::optional<std::u16string>& filename);
  void DeleteEntry(const std::u16string& name);
  v8::Local<v8::Value> Get(const std::u16string& name) const;
  std::vector<v8::Local<v8::Value>> GetAll(const std::u16string& name) const;
  bool Has(const std::u16string& name) const;
  void Set(const std::u16string& name, const std::u16string& value);
  void Set(const std::u16string& name,
           Blob* blob,
           const std::optional<std::u16string>& filename);
  bindings::PairIterationSource* CreateIterationSource();

  // An entry of a form's entry list, as Blink's AppendFromElement() adds
  // it, with each lone surrogate of the name and the value as U+FFFD.
  void AppendFromElement(const std::u16string& name,
                         const std::u16string& value);
  void AppendFromElement(const std::u16string& name, File* file);
  void AppendFromElement(const std::u16string& name, int value);
  // The canonical name of the entry list's encoding, which a form's
  // submission chooses and _charset_ gives, UTF-8 for `new FormData()`.
  std::u16string EncodingName() const;
  void SetEncoding(std::string encoding) { encoding_ = std::move(encoding); }
  // Blink's Encode(): `text` in that encoding, with an XML character
  // reference for each character that it lacks.
  std::string Encode(std::u16string_view text) const;
  // Blink's EncodeFormData(): the entries as an
  // application/x-www-form-urlencoded or text/plain body, a file entry as its
  // file's name.
  std::string EncodeFormData(form_data_encoder::EncodingType type) const;

  size_t size() const { return entries_.size(); }
  const Entry* EntryAt(size_t index) const { return entries_[index]; }

  // The entries as a multipart/form-data body, with a new boundary, their
  // names, strings and file names in the encoding, which a form's
  // submission gives the FormData of its formdata event, and UTF-8 for any
  // other.
  MultipartBody EncodeMultiPartFormData() const;

 private:
  class IterationSource;

  // The entry's value as a page sees it: its string or its File.
  static v8::Local<v8::Value> ValueOf(const Entry& entry);
  void SetEntry(Entry* entry);

  HeapVector<Entry> entries_;
  std::string encoding_ = "UTF-8";
};

}  // namespace mitto

#endif  // MITTO_DOM_FORM_DATA_H_

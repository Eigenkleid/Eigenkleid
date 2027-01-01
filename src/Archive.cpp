// Eigenkleid: gzip files and ZIP archives. miniz does the compression and reads and writes the archives.
// SPDX-License-Identifier: MPL-2.0
#include "Eigenkleid/Archive.h"

#include <algorithm>
#include <exception>
#include <fstream>
#include <functional>
#include <istream>
#include <ostream>

#define MINIZ_NO_STDIO
#define MINIZ_NO_ZLIB_APIS
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_USE_UNALIGNED_LOADS_AND_STORES 0
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#ifdef EIGENKLEID_INSTALLED_MINIZ
#include <miniz.h>
#else
#include "miniz.c"
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace Eigenkleid {
namespace archive {
namespace {

[[noreturn]] void bad(const std::string& why) { internal::raise(why, "Eigenkleid:archive:badData"); }
[[noreturn]] void endsEarly() { bad("The compressed file ends too early"); }

const mz_uint8* bytesOf(const char* s) { return reinterpret_cast<const mz_uint8*>(s); }

// Takes a deflate stream in pieces of any size, and gives the data in pieces.
class Inflater {
 public:
  using Take = std::function<void(const char*, size_t)>;

  explicit Inflater(mz_uint32 flags = 0) : m_flags(flags | TINFL_FLAG_HAS_MORE_INPUT) { tinfl_init(&m_state); }
  bool done() const { return m_done; }
  // The number of bytes that it used, which is less than n only at the end of the stream.
  size_t add(const char* s, size_t n, const Take& take) {
    size_t used = 0;
    while (!m_done) {
      size_t in = n - used, out = m_window.size() - m_at;
      const tinfl_status status =
          tinfl_decompress(&m_state, bytesOf(s) + used, &in, m_window.data(), m_window.data() + m_at, &out, m_flags);
      used += in;
      if (out) take(reinterpret_cast<const char*>(m_window.data()) + m_at, out);
      m_at = (m_at + out) % m_window.size();
      if (status < TINFL_STATUS_DONE) bad("The compressed data are damaged");
      m_done = status == TINFL_STATUS_DONE;
      if (status == TINFL_STATUS_NEEDS_MORE_INPUT) break;
    }
    return used;
  }

 private:
  tinfl_decompressor m_state;
  mz_uint32 m_flags;
  std::vector<mz_uint8> m_window = std::vector<mz_uint8>(TINFL_LZ_DICT_SIZE);
  size_t m_at = 0;
  bool m_done = false;
};

// Writes unpacked data and keeps their size and checksum. `total` counts the bytes of the whole archive.
struct Output {
  std::ostream& out;
  double& total;
  uint64_t size = 0;
  mz_ulong crc = MZ_CRC32_INIT;

  void add(const char* s, size_t n) {
    total += double(n);
    if (total > maxUnpackedBytes())
      internal::raise("The unpacked data are larger than the limit of " + internal::countText(maxUnpackedBytes()) +
                          " bytes. The user can change it with max_unpacked_bytes in the settings file, or the program "
                          "that runs the code with setMaxUnpackedBytes",
                      "Eigenkleid:archive:tooLarge");
    size += n;
    crc = mz_crc32(crc, bytesOf(s), n);
    if (!out.write(s, std::streamsize(n))) bad("The unpacked data cannot be written");
  }
};

// Bytes from a file, which is read in pieces.
struct Source {
  std::istream& in;
  std::vector<char> held = std::vector<char>(65536);
  size_t at = 0, end = 0;

  bool more() {
    if (at < end) return true;
    in.read(held.data(), std::streamsize(held.size()));
    at = 0;
    end = size_t(in.gcount());
    return end > 0;
  }
  // A number of `bytes` bytes, with the lowest byte first.
  uint32_t number(int bytes) {
    uint32_t v = 0;
    for (int k = 0; k < bytes; ++k) {
      if (!more()) endsEarly();
      v |= uint32_t(static_cast<unsigned char>(held[at++])) << 8 * k;
    }
    return v;
  }
};

void putNumber(std::ostream& out, uint32_t v) {
  for (int k = 0; k < 4; ++k) out.put(char(v >> 8 * k & 0xFF));
}

// miniz calls these functions, and no exception can pass through it.
size_t readAt(void* p, mz_uint64 at, void* to, size_t n) {
  std::istream& in = *static_cast<std::istream*>(p);
  in.clear();
  in.seekg(std::streamoff(at));
  in.read(static_cast<char*>(to), std::streamsize(n));
  return size_t(in.gcount());
}
size_t writeAt(void* p, mz_uint64 at, const void* s, size_t n) {
  std::ostream& out = *static_cast<std::ostream*>(p);
  if (mz_uint64(out.tellp()) != at) out.seekp(std::streamoff(at));
  return out.write(static_cast<const char*>(s), std::streamsize(n)) ? n : 0;
}
mz_bool put(const void* s, int n, void* p) {
  return bool(static_cast<std::ostream*>(p)->write(static_cast<const char*>(s), n));
}

// Unpacks the packed data of one file of a ZIP archive, which miniz gives in pieces.
struct Unpacking {
  Output to;
  bool deflated, extra = false;
  Inflater inflater{};
  std::exception_ptr error{};

  static size_t add(void* p, mz_uint64, const void* s, size_t n) {
    Unpacking& u = *static_cast<Unpacking*>(p);
    const char* c = static_cast<const char*>(s);
    try {
      if (!u.deflated)
        u.to.add(c, n);
      else if (u.inflater.add(c, n, [&](const char* d, size_t m) { u.to.add(d, m); }) < n)
        u.extra = true;
    } catch (...) {
      u.error = std::current_exception();
      return 0;
    }
    return n;
  }
};

}  // namespace

struct ZipReader::Data {
  std::istream& in;
  mz_zip_archive zip{};
  double total = 0;

  [[noreturn]] void failed(const std::string& what) {
    bad(what + ": " + mz_zip_get_error_string(mz_zip_get_last_error(&zip)));
  }
  // An archive can come after other data, such as a program.
  static size_t read(void* p, mz_uint64 at, void* to, size_t n) {
    Data& d = *static_cast<Data*>(p);
    return readAt(&d.in, at + mz_zip_get_archive_file_start_offset(&d.zip), to, n);
  }
};

ZipReader::ZipReader(std::istream& in) : m_data(new Data{in}) {
  in.seekg(0, std::ios::end);
  const std::streamoff size = in.tellg();
  m_data->zip.m_pRead = Data::read;
  m_data->zip.m_pIO_opaque = m_data.get();
  if (size < 0 || !mz_zip_reader_init(&m_data->zip, mz_uint64(size), MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY))
    m_data->failed("The ZIP archive cannot be read");
}
ZipReader::~ZipReader() { mz_zip_reader_end(&m_data->zip); }

size_t ZipReader::size() const { return mz_zip_reader_get_num_files(&m_data->zip); }

std::string ZipReader::name(size_t k) const {
  std::vector<char> s(mz_zip_reader_get_filename(&m_data->zip, mz_uint(k), nullptr, 0) + 1);
  const mz_uint n = mz_zip_reader_get_filename(&m_data->zip, mz_uint(k), s.data(), mz_uint(s.size()));
  return std::string(s.data(), n ? n - 1 : 0);
}

bool ZipReader::isFolder(size_t k) const { return mz_zip_reader_is_file_a_directory(&m_data->zip, mz_uint(k)) != 0; }

State ZipReader::unpack(size_t k, std::ostream& out) {
  mz_zip_archive_file_stat about;
  const std::string file = "The file '" + name(k) + "' in the ZIP archive ";
  if (!mz_zip_reader_file_stat(&m_data->zip, mz_uint(k), &about)) m_data->failed(file + "cannot be read");
  if (about.m_method != 0 && about.m_method != MZ_DEFLATED)
    bad(file + "has a compression method that is not supported");
  const auto u = std::make_unique<Unpacking>(Unpacking{{out, m_data->total}, about.m_method != 0});
  // miniz stops at the size of the directory when it unpacks, so it gives the packed data here.
  const bool read = mz_zip_reader_extract_to_callback(&m_data->zip, mz_uint(k), Unpacking::add, u.get(),
                                                      MZ_ZIP_FLAG_COMPRESSED_DATA) != 0;
  if (u->error) std::rethrow_exception(u->error);
  if (!read) m_data->failed(file + "cannot be read");
  if (u->deflated && about.m_comp_size && !u->inflater.done()) endsEarly();
  if (mz_uint32(u->to.crc) != about.m_crc32) return State::WrongChecksum;
  return u->to.size != about.m_uncomp_size || u->extra ? State::WrongSize : State::Intact;
}

void writeZip(const std::vector<ZipItem>& items, std::ostream& out, int level) {
  mz_zip_archive zip{};
  zip.m_pWrite = writeAt;
  zip.m_pIO_opaque = &out;
  const auto check = [&](mz_bool ok, const std::string& what) {
    if (!ok) bad(what + ": " + mz_zip_get_error_string(mz_zip_get_last_error(&zip)));
  };
  check(mz_zip_writer_init(&zip, 0), "The ZIP archive cannot be made");
  const std::unique_ptr<mz_zip_archive, void (*)(mz_zip_archive*)> end(&zip,
                                                                       [](mz_zip_archive* z) { mz_zip_writer_end(z); });
  for (const ZipItem& e : items) {
    // The first day that a ZIP archive can show is 1980-01-01.
    std::time_t time = std::max<std::time_t>(e.time, 315619200);
    std::ifstream in(e.file, std::ios::binary);
    std::error_code ec;
    const auto size = std::filesystem::file_size(e.file, ec);
    if (!in || ec)
      internal::raise("zip: cannot read the file '" + e.file.string() + "'", "Eigenkleid:zip:fileNotFound");
    check(
        mz_zip_writer_add_read_buf_callback(&zip, e.name.c_str(), readAt, &in, size, &time, nullptr, 0,
                                            mz_uint(level) | MZ_ZIP_FLAG_WRITE_HEADER_SET_SIZE, nullptr, 0, nullptr, 0),
        "The file '" + e.name + "' cannot be packed");
  }
  check(mz_zip_writer_finalize_archive(&zip), "The ZIP archive cannot be made");
}

// A gzip file. Ref: Deutsch, RFC 1952 (1996). https://doi.org/10.17487/RFC1952
void writeGzip(std::istream& in, std::ostream& out, const std::string& name, std::time_t time, int level) {
  out.write("\x1f\x8b\x08\x08", 4);
  putNumber(out, uint32_t(time));
  out.put('\0').put('\xff');
  out.write(name.c_str(), std::streamsize(name.size() + 1));
  const auto state = std::make_unique<tdefl_compressor>();
  tdefl_init(state.get(), put, &out, int(tdefl_create_comp_flags_from_zip_params(level, -15, MZ_DEFAULT_STRATEGY)));
  uint32_t size = 0;
  mz_ulong crc = MZ_CRC32_INIT;
  for (Source s{in}; s.more(); s.at = s.end) {
    crc = mz_crc32(crc, bytesOf(s.held.data()), s.end);
    size += uint32_t(s.end);
    if (tdefl_compress_buffer(state.get(), s.held.data(), s.end, TDEFL_NO_FLUSH) != TDEFL_STATUS_OKAY) return;
  }
  tdefl_compress_buffer(state.get(), nullptr, 0, TDEFL_FINISH);
  putNumber(out, uint32_t(crc));
  putNumber(out, size);
}

void readGzip(std::istream& in, std::ostream& out) {
  Source s{in};
  double total = 0;
  // A gzip file has one or more members. Other data after a member are ignored.
  for (bool first = true; first || s.more(); first = false) {
    if (!s.more() || s.number(1) != 0x1f || !s.more() || s.number(1) != 0x8b) {
      if (first) bad("The file is not a gzip file");
      return;
    }
    if (s.number(1) != MZ_DEFLATED) bad("The gzip file has a compression method that is not supported");
    const uint32_t flags = s.number(1);
    s.number(4);
    s.number(2);
    if (flags & 4)
      for (uint32_t n = s.number(2); n > 0; --n) s.number(1);
    for (const uint32_t text : {8u, 16u})
      while ((flags & text) && s.number(1) != 0) continue;
    if (flags & 2) s.number(2);
    Output to{out, total};
    const auto inflater = std::make_unique<Inflater>();
    while (!inflater->done()) {
      if (!s.more()) endsEarly();
      s.at += inflater->add(s.held.data() + s.at, s.end - s.at, [&](const char* d, size_t n) { to.add(d, n); });
    }
    const uint32_t crc = s.number(4), size = s.number(4);
    if (crc != uint32_t(to.crc) || size != uint32_t(to.size)) bad("The checksum of the compressed data is wrong");
  }
}

std::string inflateZlib(const std::string& in, size_t limit) {
  std::string out;
  const auto inflater = std::make_unique<Inflater>(TINFL_FLAG_PARSE_ZLIB_HEADER);
  inflater->add(in.data(), in.size(), [&](const char* s, size_t n) {
    if (n > limit - out.size())
      internal::raise("The unpacked data are too large", "Eigenkleid:array:SizeLimitExceeded");
    out.append(s, n);
  });
  if (!inflater->done()) endsEarly();
  return out;
}

}  // namespace archive
}  // namespace Eigenkleid

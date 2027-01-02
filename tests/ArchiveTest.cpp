// The gzip files and ZIP archives of src/Archive.cpp: all sizes and levels, damaged files, and archives of other kinds.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"
#include "Eigenkleid/Archive.h"
#include <fstream>
#include <random>
#include <sstream>

#ifdef EIGENKLEID_WITH_ARCHIVES

namespace {

namespace fs = std::filesystem;
using Eigenkleid::archive::State;
using Eigenkleid::archive::ZipReader;

class Archives : public ::testing::Test {
 protected:
  void SetUp() override {
    dir = fs::temp_directory_path() / ("eigenkleid_archives_" + std::to_string(std::random_device{}()));
    fs::create_directories(dir);
  }
  void TearDown() override {
    Eigenkleid::setMaxUnpackedBytes(limit);
    std::error_code ec;
    fs::remove_all(dir, ec);
  }
  fs::path file(const std::string& name, const std::string& data) const {
    std::ofstream(dir / name, std::ios::binary) << data;
    return dir / name;
  }

  fs::path dir;
  const double limit = Eigenkleid::maxUnpackedBytes();
};

std::string gzip(const std::string& data, int level) {
  std::istringstream in(data);
  std::ostringstream out;
  Eigenkleid::archive::writeGzip(in, out, "name", 1, level);
  return out.str();
}
std::string gunzip(const std::string& packed) {
  std::istringstream in(packed);
  std::ostringstream out;
  Eigenkleid::archive::readGzip(in, out);
  return out.str();
}
std::string little(uint64_t v, int bytes) {
  std::string s;
  for (int k = 0; k < bytes; ++k) s += char(v >> 8 * k);
  return s;
}
// 0: zeros, 1: text, 2: random bytes, which cannot be compressed.
std::string sample(int kind, size_t n) {
  std::mt19937 random(unsigned(n) + 7);
  std::string s(n, '\0');
  for (size_t k = 0; kind > 0 && k < n; ++k) s[k] = kind == 1 ? char('a' + random() % 7 * (k % 5) / 4) : char(random());
  return s;
}
struct Unpacked {
  State state;
  std::string data;
};
Unpacked unpack(ZipReader& zip, size_t k) {
  std::ostringstream out;
  const State state = zip.unpack(k, out);
  return {state, out.str()};
}
std::string identifierOf(const std::function<void()>& f) {
  try {
    f();
  } catch (const Eigenkleid::Error& e) {
    return e.identifier();
  }
  return "";
}

TEST_F(Archives, SizesAndLevels) {
  for (int level : {0, 1, 6, 9}) {
    std::vector<Eigenkleid::archive::ZipItem> items;
    std::vector<std::string> all;
    for (int kind : {0, 1, 2})
      for (size_t n : {0, 1, 3, 4, 257, 258, 259, 32767, 32768, 32769, 65535, 65536, 65537, 300001}) {
        all.push_back(sample(kind, n));
        EXPECT_EQ(gunzip(gzip(all.back(), level)), all.back()) << level << " " << kind << " " << n;
        const std::string name = std::to_string(kind) + "/" + std::to_string(n);
        items.push_back({name, file(std::to_string(all.size()), all.back()), 1000000000});
      }
    std::stringstream archive;
    Eigenkleid::archive::writeZip(items, archive, level);
    ZipReader zip(archive);
    ASSERT_EQ(zip.size(), all.size());
    for (size_t k = 0; k < all.size(); ++k) {
      EXPECT_EQ(zip.name(k), items[k].name);
      const Unpacked u = unpack(zip, k);
      EXPECT_TRUE(u.state == State::Intact && u.data == all[k]) << level << " " << zip.name(k);
    }
  }
}

// The file is read in pieces of 65536 bytes, so the end of the compressed data comes at each place near that limit.
TEST_F(Archives, EndsNearTheLimitOfAPiece) {
  for (size_t n = 65490; n < 65540; ++n) {
    const std::string data = sample(2, n);
    EXPECT_EQ(gunzip(gzip(data, 6)), data) << n;
    EXPECT_EQ(gunzip(gzip(data, 6) + gzip("more", 6) + "other data"), data + "more") << n;
  }
}

// Each damaged file gives an error, or data; the sanitizers check the rest.
TEST_F(Archives, DamagedFiles) {
  Eigenkleid::setMaxUnpackedBytes(1e6);
  const std::string text = sample(1, 400);
  std::ostringstream made;
  Eigenkleid::archive::writeZip(
      {{"a", file("a", text), 0}, {"b/c", file("c", sample(2, 90)), 0}, {"d", file("d", sample(0, 5000)), 0}}, made);
  const std::string whole = made.str(), gz = gzip(text, 6);
  const auto readZip = [](const std::string& s) {
    std::istringstream in(s);
    ZipReader zip(in);
    for (size_t k = 0; k < zip.size(); ++k) unpack(zip, k);
  };
  const auto allowed = [](const std::string& id) {
    return id.empty() || id == "Eigenkleid:archive:badData" || id == "Eigenkleid:archive:tooLarge";
  };
  for (size_t k = 0; k < gz.size(); ++k)
    EXPECT_EQ(identifierOf([&] { gunzip(gz.substr(0, k)); }), "Eigenkleid:archive:badData") << k;
  for (size_t k = 0; k < whole.size(); ++k)
    EXPECT_EQ(identifierOf([&] { readZip(whole.substr(0, k)); }), "Eigenkleid:archive:badData") << k;
  std::mt19937 random(5);
  for (int round = 0; round < 8000; ++round) {
    std::string s = round % 2 ? whole : gz;
    for (int k = 0, n = 1 + round % 4; k < n; ++k) s[random() % s.size()] = char(random());
    if (round % 16 > 13) s.erase(random() % s.size(), 1 + random() % 20);
    const std::string id = identifierOf([&] { round % 2 ? readZip(s) : void(gunzip(s)); });
    EXPECT_TRUE(allowed(id)) << round << " " << id;
  }
}

TEST_F(Archives, Limit) {
  std::stringstream made;
  const fs::path f = file("a", sample(0, 60000));
  Eigenkleid::archive::writeZip({{"a", f, 0}, {"b", f, 0}}, made);
  const std::string gz = gzip(sample(0, 60000), 6), large = "Eigenkleid:archive:tooLarge";
  Eigenkleid::setMaxUnpackedBytes(60000);
  EXPECT_EQ(gunzip(gz).size(), 60000u);
  EXPECT_EQ(identifierOf([&] { gunzip(gz + gz); }), large);
  ZipReader zip(made);
  EXPECT_EQ(unpack(zip, 0).data.size(), 60000u);
  EXPECT_EQ(identifierOf([&] { unpack(zip, 1); }), large);
}

// The compressed parts of MAT-files.
TEST_F(Archives, Zlib) {
  const std::string hello("\x78\x9c\xcb\x48\xcd\xc9\xc9\x07\x00\x06\x2c\x02\x15", 13);
  EXPECT_EQ(Eigenkleid::archive::inflateZlib(hello, 5), "hello");
  EXPECT_EQ(identifierOf([&] { Eigenkleid::archive::inflateZlib(hello, 4); }), "Eigenkleid:array:SizeLimitExceeded");
  std::string wrong = hello;
  wrong.back() = '\0';
  for (const std::string& s : {wrong, hello.substr(0, 12), hello.substr(0, 5), std::string()})
    EXPECT_EQ(identifierOf([&] { Eigenkleid::archive::inflateZlib(s, 5); }), "Eigenkleid:archive:badData");
}

// The files that came before the limit go too, but not the other files of the folder.
TEST_F(Archives, LimitOfUnzip) {
  const fs::path f = file("a", sample(0, 60000)), in = dir / "in";
  std::ofstream archive(dir / "x.zip", std::ios::binary);
  Eigenkleid::archive::writeZip({{"a", f, 0}, {"b/c", f, 0}, {"d", f, 0}}, archive);
  archive.close();
  fs::create_directories(in);
  file("in/other", "text");
  Eigenkleid::setMaxUnpackedBytes(150000);
  Classes c;
  const std::string call = "unzip('" + (dir / "x.zip").string() + "', '" + in.string() + "')";
  for (const std::string prefix : {"Other", "Eigenkleid"}) {
    Eigenkleid::setErrorPrefix(prefix);
    EXPECT_EQ(c(call), "error " + prefix + ":archive:tooLarge");
    std::vector<std::string> left;
    for (const auto& e : fs::recursive_directory_iterator(in))
      if (e.is_regular_file()) left.push_back(e.path().filename().string());
    EXPECT_EQ(left, std::vector<std::string>{"other"});
  }
  Eigenkleid::setMaxUnpackedBytes(180000);
  EXPECT_EQ(c("numel(" + call + ")"), "double 1x1 3");
}

// An archive with one stored file, as other programs write it.
struct Stored {
  std::string data = "hello", before, extra, name = "a";
  unsigned flags = 0, method = 0;
  uint32_t crc = 0x3610a686, size = 5, attributes = 0;

  std::string bytes() const {
    const std::string common = little(flags, 2) + little(method, 2) + little(0x21 << 16, 4);
    const bool after = (flags & 8) != 0;
    const std::string numbers = little(crc, 4) + little(size, 4) + little(size, 4);
    std::string s = "PK\3\4" + little(20, 2) + common + (after ? std::string(12, '\0') : numbers) +
                    little(name.size(), 2) + little(0, 2) + name + data;
    if (after) s += "PK\7\x08" + numbers;
    const size_t start = s.size();
    s += "PK\1\2" + little(0x314, 2) + little(20, 2) + common + numbers + little(name.size(), 2) +
         little(extra.size(), 2) + little(0, 6) + little(attributes, 4) + little(0, 4) + name + extra;
    const size_t length = s.size() - start;
    return before + s + "PK\5\6" + little(0, 4) + little(1, 2) + little(1, 2) + little(length, 4) + little(start, 4) +
           little(0, 2);
  }
  std::string unpacked() const {
    std::istringstream in(bytes());
    ZipReader zip(in);
    const Unpacked u = unpack(zip, 0);
    return u.state == State::Intact ? u.data : "damaged";
  }
};

TEST_F(Archives, OtherKinds) {
  Stored a;
  EXPECT_EQ(a.unpacked(), "hello");
  a.flags = 8;  // the sizes come after the data
  EXPECT_EQ(a.unpacked(), "hello");
  a.before = "#!/bin/sh and a program";
  EXPECT_EQ(a.unpacked(), "hello");
  Stored zip64;
  zip64.size = 0xFFFFFFFFu;
  zip64.extra = little(1, 2) + little(16, 2) + little(5, 8) + little(5, 8);
  EXPECT_EQ(zip64.unpacked(), "hello");
  Stored encrypted, method;
  encrypted.flags = 1;
  method.method = 12;
  for (const Stored& s : {encrypted, method})
    EXPECT_EQ(identifierOf([&] { s.unpacked(); }), "Eigenkleid:archive:badData");
}

// No name in an archive leads out of the folder, and a symbolic link becomes a file with the text of the link.
TEST_F(Archives, NamesAndLinks) {
  Classes c;
  const std::string call = "unzip('" + (dir / "x.zip").string() + "', '" + (dir / "in").string() + "')";
  for (const char* name : {"../a", "b/../../a", "/a", "C:/a", "b\\a", "..", ""}) {
    Stored s;
    s.name = name;
    file("x.zip", s.bytes());
    EXPECT_EQ(c(call), "error Eigenkleid:unzip:badName") << name;
  }
  EXPECT_FALSE(fs::exists(dir / "a"));
  Stored null, link;
  null.name = std::string("a\0b", 3);
  file("x.zip", null.bytes());
  EXPECT_EQ(c(call), "error Eigenkleid:unzip:badName");
  link.attributes = 0120777u << 16;
  file("x.zip", link.bytes());
  EXPECT_EQ(c("numel(" + call + ")"), "double 1x1 1");
  EXPECT_TRUE(fs::is_regular_file(fs::symlink_status(dir / "in" / "a")));
}

}  // namespace

#else

TEST(Interp, ArchivesNotAvailable) {
  Classes c;
  c("d = tempname; mkdir(d); f = [d '/a.gz']; h = fopen(f, 'w'); fwrite(h, 'x'); fclose(h);");
  for (const char* code : {"gzip(f)", "gunzip(f)", "zip([d '/z'], f)", "unzip(f, d)"})
    EXPECT_EQ(c(code), "error Eigenkleid:archive:notAvailable") << code;
  EXPECT_EQ(c("n = sum(~[dir(d).isdir]); rmdir(d, 's'); n"), "double 1x1 1");
}

#endif

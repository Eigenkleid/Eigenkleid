// Eigenkleid: zip, unzip, gzip, gunzip, tar and untar.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryArchive_H
#define Eigenkleid_LibraryArchive_H

#include "Archive.h"
#include "Library.h"
#include "TarFile.h"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <random>

namespace Eigenkleid {
namespace internal {

template <typename Config>
void Lib<Config>::registerArchive(In& in) {
  namespace fs = files::fs;
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f)); };
  static const auto reading = [](const fs::path& p, const std::string& fn) {
    files::ifstream f(p, std::ios::binary);
    if (!f || fs::is_directory(p))
      raise(fn + ": cannot read the file '" + p.string() + "'", "Eigenkleid:" + fn + ":fileNotFound");
    return f;
  };
  // Lets `fill` write a file, with another name until it is complete.
  static const auto writeWith = [](const fs::path& p, const std::string& fn,
                                   const std::function<void(std::ostream&)>& fill) {
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path part = p;
    part += ".part" + std::to_string(std::random_device{}());
    files::ofstream f(part, std::ios::binary);
    const auto failed = [&] {
      raise(fn + ": cannot write the file '" + p.string() + "'", "Eigenkleid:" + fn + ":cannotWrite");
    };
    try {
      if (!f) failed();
      fill(f);
      f.close();
      if (!f) failed();
      fs::rename(part, p, ec);
      if (ec) failed();
    } catch (...) {
      const bool full = !f;
      f.close();
      fs::remove(part, ec);
      if (full) failed();
      throw;
    }
  };
  static const auto secondsOf = [](const fs::path& p) {
    std::error_code ec;
    const auto age = fs::file_time_type::clock::now() - fs::last_write_time(p, ec);
    return ec ? std::time(nullptr) : std::time(nullptr) - std::chrono::duration_cast<std::chrono::seconds>(age).count();
  };
  // The files that the names give, relative to root; '*' matches in the last part of a name.
  static const auto expand = [](const Array& a, const fs::path& root, const std::string& fn) {
    std::vector<fs::path> files;
    for (const std::string& name : cellStrings(a, "File name")) {
      const fs::path p(name);
      const std::string pattern = p.filename().string();
      std::error_code ec;
      if (pattern.find('*') == std::string::npos) {
        if (name.empty() || !fs::exists(root / p, ec))
          raise(fn + ": the file '" + name + "' does not exist", "Eigenkleid:" + fn + ":fileNotFound");
        files.push_back(p);
        continue;
      }
      std::vector<fs::path> found;
      const fs::path folder = (root / p).parent_path();
      for (fs::directory_iterator it(folder.empty() ? fs::path(".") : folder, ec), end; !ec && it != end;
           it.increment(ec))
        if (globMatch(pattern, it->path().filename().string()))
          found.push_back(p.parent_path() / it->path().filename());
      if (found.empty()) raise(fn + ": no file matches '" + name + "'", "Eigenkleid:" + fn + ":fileNotFound");
      std::sort(found.begin(), found.end());
      files.insert(files.end(), found.begin(), found.end());
    }
    return files;
  };
  static const auto filesIn = [](const fs::path& folder) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
      if (it->is_regular_file()) files.push_back(it->path());
    std::sort(files.begin(), files.end());
    return files;
  };
  static const auto result = [](const std::vector<std::string>& names, int nargout) -> Values {
    if (nargout == 0) return {};
    return one(cellOfStrings(names, {names.empty() ? 0 : 1, Eigen::Index(names.size())}));
  };

  // An archive must not write outside of the folder.
  static const auto checkInside = [](const std::string& name, const std::string& fn) {
    const fs::path relative = fs::path(name).lexically_normal();
    const std::string first = relative.empty() ? "" : relative.begin()->string();
    const bool drive = first.size() > 1 && first[1] == ':' && std::isalpha(static_cast<unsigned char>(first[0]));
    if (first.empty() || relative.has_root_path() || first == ".." || drive || name.find('\\') != std::string::npos ||
        name.find('\0') != std::string::npos)
      raise(fn + ": the name '" + name + "' is not inside the folder", "Eigenkleid:" + fn + ":badName");
  };

  def("zip", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 2, 3);
    fs::path target = text(a[0], "Archive name");
    if (!target.has_extension()) target += ".zip";
    const fs::path root = a.size() > 2 ? text(a[2], "Folder name") : std::string();
    std::vector<archive::ZipItem> items;
    std::vector<std::string> names;
    std::error_code ec;
    const auto add = [&](const fs::path& p, const fs::path& name) {
      if (fs::weakly_canonical(p, ec) == fs::weakly_canonical(target, ec)) return;
      if (fs::is_directory(p, ec) || !fs::exists(files::readable(p), ec))
        raise("zip: cannot read the file '" + p.string() + "'", "Eigenkleid:zip:fileNotFound");
      items.push_back({name.generic_string(), p, secondsOf(p)});
      names.push_back(items.back().name);
    };
    // A name from outside the folder has only its last part in the archive.
    for (const fs::path& f : expand(a[1], root, "zip")) {
      fs::path name = f.lexically_normal();
      if (!name.has_filename()) name = name.parent_path();
      const bool outside = name.is_absolute() || *name.begin() == "..";
      const fs::path base = outside ? name.filename() : name == "." ? fs::path() : name;
      if (!fs::is_directory(root / f, ec)) {
        add(root / f, base);
        continue;
      }
      for (const fs::path& p : filesIn(root / f)) add(p, base / p.lexically_relative(root / f));
    }
    writeWith(target, "zip", [&](std::ostream& out) { archive::writeZip(items, out); });
    return result(names, nargout);
  });

  // As with Octave, a complete file with a wrong checksum or size stays, and the error comes after all files.
  def("unzip", [](In&, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    fs::path source = text(a[0], "Archive name");
    std::error_code ec;
    if (!fs::exists(source, ec) && !source.has_extension()) source += ".zip";
    const fs::path folder = a.size() > 1 ? text(a[1], "Folder name") : std::string();
    if (!folder.empty()) fs::create_directories(files::writable(folder), ec);
    files::ifstream file = reading(source, "unzip");
    archive::ZipReader zip(file);
    for (size_t k = 0; k < zip.size(); ++k) {
      checkInside(zip.name(k), "unzip");
    }
    std::vector<std::string> names;
    std::string damaged;
    archive::State damage = archive::State::Intact;
    for (size_t k = 0; k < zip.size(); ++k) {
      const std::string name = zip.name(k);
      const fs::path p = folder / fs::path(name).lexically_normal();
      if (zip.isFolder(k)) {
        fs::create_directories(p, ec);
        continue;
      }
      archive::State state = archive::State::Intact;
      try {
        writeWith(p, "unzip", [&](std::ostream& out) { state = zip.unpack(k, out); });
      } catch (const Error& e) {
        // The limit protects the disk, so the files of this call go too.
        if (e.identifier() == visibleId("Eigenkleid:archive:tooLarge"))
          for (const std::string& file : names) fs::remove(file, ec);
        throw;
      }
      names.push_back(p.string());
      if (state != archive::State::Intact && damage == archive::State::Intact) {
        damaged = name;
        damage = state;
      }
    }
    if (damage == archive::State::WrongSize)
      raise("unzip: the size of the file '" + damaged + "' in the archive is wrong", "Eigenkleid:archive:badData");
    if (damage == archive::State::WrongChecksum)
      raise("unzip: the checksum of the file '" + damaged + "' is wrong", "Eigenkleid:unzip:badChecksum");
    return result(names, nargout);
  });

  // names = tar(file, files, folder): .tgz and .gz at the end of the name compress it. Folders have / at their end.
  static const auto listed = [](const std::vector<std::string>& names, int nargout) -> Values {
    if (nargout == 0) return {};
    return one(cellOfStrings(names, {Eigen::Index(names.size()), names.empty() ? 0 : 1}));
  };
  static const auto compressed = [](const fs::path& p) {
    const std::string e = lower(p.extension().string());
    return e == ".tgz" || e == ".gz";
  };
  // A file with a name of its own that disappears.
  struct Scratch {
    fs::path path;
    explicit Scratch(const fs::path& p) : path(p) { path += ".tar" + std::to_string(std::random_device{}()); }
    ~Scratch() {
      std::error_code ec;
      fs::remove(path, ec);
    }
    Scratch(const Scratch&) = delete;
    Scratch& operator=(const Scratch&) = delete;
  };
  def("tar", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 2, 3);
    fs::path target = text(a[0], "Archive name");
    if (!target.has_extension()) target += ".tar";
    const fs::path root = a.size() > 2 ? text(a[2], "Folder name") : std::string();
    const std::vector<fs::path> given = expand(a[1], root, "tar");
    std::vector<std::string> names;
    size_t left = 0;
    std::error_code ec;
    const auto fill = [&](std::ostream& out) {
      archive::TarWriter tar(out);
      const std::function<void(const fs::path&, const std::string&)> add = [&](const fs::path& p,
                                                                               const std::string& name) {
        in.checkInterrupt();
        if (fs::weakly_canonical(p, ec) == fs::weakly_canonical(target, ec)) return;
        if (fs::is_directory(p, ec)) {
          if (!name.empty()) {
            tar.folder(name, secondsOf(p));
            names.push_back(name + "/");
          }
          std::vector<fs::path> inside;
          for (fs::directory_iterator it(p, ec), end; !ec && it != end; it.increment(ec)) inside.push_back(it->path());
          std::sort(inside.begin(), inside.end());
          // The file of a link goes into the archive, but not a folder of a link, which can contain itself.
          for (const fs::path& f : inside)
            if (fs::symlink_status(f, ec).type() == fs::file_type::symlink &&
                (!fs::exists(f, ec) || fs::is_directory(f, ec)))
              ++left;
            else
              add(f, (name.empty() ? "" : name + "/") + f.filename().generic_string());
          return;
        }
        files::ifstream f = reading(p, "tar");
        const bool runs = (fs::status(p, ec).permissions() & fs::perms::owner_exec) != fs::perms::none;
        tar.file(name, uint64_t(fs::file_size(p)), secondsOf(p), runs, f);
        names.push_back(name);
      };
      for (const fs::path& f : given) {
        fs::path name = f.lexically_normal();
        if (!name.has_filename()) name = name.parent_path();
        const bool outside = name.is_absolute() || *name.begin() == "..";
        add(root / f, outside ? name.filename().generic_string() : name == "." ? "" : name.generic_string());
      }
      tar.finish();
    };
    if (compressed(target)) {
      const Scratch plain(target);
      writeWith(plain.path, "tar", fill);
      files::ifstream f = reading(plain.path, "tar");
      writeWith(target, "tar", [&](std::ostream& out) { archive::writeGzip(f, out, "", std::time(nullptr)); });
    } else {
      writeWith(target, "tar", fill);
    }
    if (left > 0) in.printError("Warning: tar: " + std::to_string(left) + " links are left out\n");
    return listed(names, nargout);
  });
  def("untar", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, 2);
    fs::path source = text(a[0], "Archive name");
    std::error_code ec;
    for (const char* e : {".tar", ".tar.gz", ".tgz"})
      if (!fs::exists(source, ec) && !source.has_extension() && fs::exists(source.string() + e, ec)) source += e;
    const fs::path folder = a.size() > 1 ? text(a[1], "Folder name") : std::string();
    files::ifstream file = reading(source, "untar");
    if (!folder.empty()) fs::create_directories(files::writable(folder), ec);
    std::vector<std::string> names;
    size_t left = 0;
    const auto unpack = [&](std::istream& data) {
      archive::TarReader tar(data);
      archive::TarEntry e;
      while (tar.next(e)) {
        in.checkInterrupt();
        if (fs::path(e.name).lexically_normal() == "." || e.name == "./") continue;
        checkInside(e.name, "untar");
        const fs::path p = folder / fs::path(e.name).lexically_normal();
        if (e.type == '5') {
          fs::create_directories(p, ec);
        } else if (e.type == '0') {
          writeWith(p, "untar", [&](std::ostream& out) { tar.copyTo(out); });
          if (e.executable) fs::permissions(p, fs::perms::owner_exec, fs::perm_options::add, ec);
        } else {
          ++left;
          continue;
        }
        names.push_back(e.name);
      }
    };
    const bool gzip = file.get() == 0x1f && file.get() == 0x8b;
    file.clear();
    file.seekg(0);
    if (gzip) {
      const Scratch plain(fs::temp_directory_path() / "eigenkleid");
      writeWith(plain.path, "untar", [&](std::ostream& out) { archive::readGzip(file, out); });
      files::ifstream data = reading(plain.path, "untar");
      unpack(data);
    } else {
      unpack(file);
    }
    if (left > 0) in.printError("Warning: untar: " + std::to_string(left) + " links or devices are left out\n");
    return listed(names, nargout);
  });

  for (bool pack : {true, false})
    def(pack ? "gzip" : "gunzip", [pack](In&, Values& a, int nargout) -> Values {
      nargs(a, 1, 2);
      const std::string fn = pack ? "gzip" : "gunzip";
      const bool elsewhere = a.size() > 1;
      const fs::path folder = elsewhere ? text(a[1], "Folder name") : std::string();
      std::vector<fs::path> files;
      for (const fs::path& f : expand(a[0], fs::path(), fn)) {
        if (!fs::is_directory(f)) {
          files.push_back(f);
          continue;
        }
        for (const fs::path& p : filesIn(f))
          if ((p.extension() == ".gz") != pack) files.push_back(p);
      }
      std::vector<std::string> names;
      for (const fs::path& f : files) {
        files::ifstream in = reading(f, fn);
        fs::path to = elsewhere ? folder / f.filename() : f;
        if (pack)
          to += ".gz";
        else if (lower(f.extension().string()) == ".gz")
          to.replace_extension();
        else if (!elsewhere || fs::weakly_canonical(to) == fs::weakly_canonical(f))
          raise("gunzip: the name of the file '" + f.string() + "' must end with .gz", "Eigenkleid:gunzip:badName");
        writeWith(to, fn, [&](std::ostream& out) {
          if (pack)
            archive::writeGzip(in, out, f.filename().string(), secondsOf(f));
          else
            archive::readGzip(in, out);
        });
        names.push_back(to.string());
      }
      return result(names, nargout);
    });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryArchive_H

// EigenKleid: the virtual folder "toolbox" in the folder of the installation.
// SPDX-License-Identifier: MPL-2.0
#include <filesystem>
#include <fstream>

#include "InterpTest.h"

namespace {

namespace fs = std::filesystem;

// An installation folder without a folder "toolbox", and the variables t for that folder and f for a file in it.
struct Toolbox : ::testing::Test {
  fs::path root = fs::path(::testing::TempDir()) / (std::string("eigenkleid-toolbox-") +
                                                    ::testing::UnitTest::GetInstance()->current_test_info()->name());
  Classes c;
  Toolbox() {
    fs::remove_all(root);
    fs::create_directories(root);
    std::ofstream(root / "note.txt") << "text";
    c.q.in.setInstallFolder(root.string());
    c("t = fullfile(matlabroot, 'toolbox'); f = which('knnsearch'); n = [t '/new.txt']; r = matlabroot;");
  }
  ~Toolbox() override {
    // No call made the folder on the disk.
    EXPECT_FALSE(fs::exists(root / "toolbox"));
    fs::remove_all(root);
  }
};

TEST_F(Toolbox, NamesAgree) {
  expectTrue(
      c, {
             "strcmp(f, [t '/stats/knnsearch.m']) && strcmp(which('knnsearch.m'), f) && strcmp(which(f), f)",
             "strcmp(which('sin'), ['built-in (' t '/matlab/math/sin.m)'])",
             "exist('knnsearch') == 2 && exist(f) == 2 && exist(f, 'file') == 2 && exist(f, 'dir') == 0 && isfile(f)",
             "exist('sin') == 5 && exist('sin', 'builtin') == 5 && exist('knnsearch', 'builtin') == 0",
             "exist([t '/stats']) == 7 && exist([t '/stats'], 'dir') == 7 && isfolder([t '/stats/']) && ~isfile([t "
             "'/stats'])",
             "isfolder([t '//stats/../optim']) && ~isfolder([t '/none']) && exist([t '/stats/none.m']) == 0",
             "isequal(isfile({f, [t '/stats/none.m'], [r '/note.txt']}), [true false true])",
             "s = functions(@knnsearch); strcmp(s.file, f)",
             // A product, a group of the language, a function that has its subject from the list of others, a class,
             // a class in a package and a helper.
             "strcmp(which('linprog'), [t '/optim/linprog.m']) && strcmp(which('tf'), [t '/matlab/control/tf.m'])",
             "strcmp(which('hann'), [t '/signal/hann.m']) && strcmp(which('wrapToPi'), [t '/map/wrapToPi.m']) && "
             "strcmp(which('zscore'), [t '/stats/zscore.m']) && "
             "strcmp(which('array2table'), [t '/matlab/containers/array2table.m'])",
             "strcmp(which('inputParser'), [t '/matlab/lang/inputParser.m'])",
             "isfile([t '/matlab/unittest/+eigenkleid/+unittest/TestCase.m'])",
             "isfile([t '/matlab/math/private/el_check.m'])",
             // The path of the installation in another form, and a relative one.
             "old = cd(r); ok = isfile('toolbox/stats/knnsearch.m') && ~isfile('stats/knnsearch.m'); cd(old); ok",
         });
}

// The installation reached through a symbolic link: matlabroot with the link and the current folder without it, as with
// the temporary folder of macOS, and the reverse.
TEST_F(Toolbox, SymbolicLinks) {
  // One more link above both, as /var on macOS, so that the names of the tests are never the names without links.
  fs::create_directories(root / "disk");
  fs::create_directory_symlink(root / "disk", root / "above");
  const fs::path link = root / "above" / "link", real = root / "above" / "real";
  fs::create_directories(real / "sub");
  fs::create_directory_symlink(real, link);
  c("inside = 'isfile(''toolbox/stats/knnsearch.m'') && ~isfile(''stats/knnsearch.m'') && isfolder(''toolbox'')';");
  c.q.in.setVar("a", Array::chars(link.string()));
  c.q.in.setVar("b", Array::chars(real.string()));
  for (const fs::path& given : {link, real}) {
    c.q.in.setInstallFolder(given.string());
    expectTrue(c, {
                      "old = cd(a); ok = eval(inside); cd(old); ok",
                      "old = cd(b); ok = eval(inside); cd(old); ok",
                      "old = cd([b '/sub']); ok = isfile('../toolbox/stats/knnsearch.m'); cd(old); ok",
                      "isfile([a '/toolbox/stats/knnsearch.m']) && isfile([b '/toolbox/stats/knnsearch.m'])",
                      "~isfile([a '/sub/toolbox/stats/knnsearch.m'])",
                      "any(strcmp({dir(a).name}, 'toolbox')) && any(strcmp({dir(b).name}, 'toolbox'))",
                      "strcmp(which('knnsearch'), [matlabroot '/toolbox/stats/knnsearch.m'])",
                  });
    EXPECT_EQ(c("mkdir([a '/toolbox/new'])"), "error EigenKleid:toolbox:readOnly");
    EXPECT_EQ(c("fileread([b '/toolbox/stats/knnsearch.m'])"), "error EigenKleid:toolbox:builtIn");
  }
  // A second link, which the program does not know.
  fs::create_directory_symlink(real, root / "other");
  c.q.in.setVar("o", Array::chars((root / "other").string()));
  expectTrue(c, {
                    "isfile([o '/toolbox/stats/knnsearch.m']) && ~isfile([o '/sub/toolbox/stats/knnsearch.m'])",
                    "any(strcmp({dir(o).name}, 'toolbox')) && ~any(strcmp({dir([o '/sub']).name}, 'toolbox'))",
                    "any(strcmp(strsplit(genpath(o), pathsep), [o '/toolbox/stats']))",
                });
  EXPECT_FALSE(fs::exists(real / "toolbox"));
}

TEST_F(Toolbox, Lists) {
  expectTrue(
      c, {
             "d = dir([t '/stats']); isequal({d(1:2).name}, {'.', '..'}) && any(strcmp({d.name}, 'knnsearch.m')) && "
             "issorted({d(3:end).name}) && all(strcmp({d.folder}, [t '/stats']))",
             "d = dir(f); isscalar(d) && strcmp(d.name, 'knnsearch.m') && d.bytes == 0 && ~d.isdir && "
             "abs(d.datenum - now) < 1",
             "d = dir([t '/stats/normp*.m']); isequal({d.name}, {'normpdf.m'})",
             "d = dir([t '/**/linprog.m']); isscalar(d) && strcmp(d.folder, [t '/optim'])",
             "d = dir([t '/rl']); numel(d) == 2",
             "d = dir(r); isequal({d.name}, {'.', '..', 'note.txt', 'toolbox'}) && d(4).isdir",
             "d = dir(t); all([d.isdir])",
             "isfolder([t '/..']) && isfile([t '/stats/../../note.txt']) && strcmp(fileread([t '/../note.txt']), "
             "'text') && isequal(dir([t '/../*.txt']).name, "
             "'note.txt')",
             "w = what([t '/optim']); strcmp(w.path, [t '/optim']) && any(strcmp(w.m, 'linprog.m')) && isempty(w.mat)",
             "w = what([t '/matlab/unittest']); isequal(w.packages, {'eigenkleid'})",
             "p = strsplit(genpath(t), pathsep); any(strcmp(p, [t '/matlab/control'])) && ~any(contains(p, "
             "'private')) && ~any(contains(p, '+'))",
             "p = strsplit(genpath(r), pathsep); strcmp(p{1}, r) && any(strcmp(p, [t '/stats']))",
             "[ok, a] = fileattrib(f); ok && strcmp(a.Name, f) && ~a.directory && a.UserRead && ~a.UserWrite",
             "p = path; addpath(genpath(t)); a = isequal(path, p); path(genpath(t)); b = isempty(path); path(p); "
             "rmpath([t '/stats']); a && b && isequal(path, p)",
         });
  // A real folder with this name stays hidden.
  fs::create_directories(root / "toolbox" / "mine");
  expectTrue(c, {"~isfolder([t '/mine']) && isfolder([t '/stats']) && sum(strcmp({dir(r).name}, 'toolbox')) == 1"});
  fs::remove_all(root / "toolbox");
}

TEST_F(Toolbox, FilesHaveNoText) {
  const std::string error = "error EigenKleid:toolbox:builtIn";
  for (const char* code : {"fileread(f)", "type(f)", "type('knnsearch')", "readlines(f)", "load(f)", "imread(f)",
                           "audioread(f)", "xmlread(f)", "run(f)", "gzip(f)", "zip([r '/a.zip'], f)",
                           "zip([r '/a.zip'], [t '/stats'])", "tar([r '/a.tar'], f)", "tar([r '/a.tar'], [t '/stats'])",
                           "copyfile(f, r)", "copyfile([t '/stats/*'], r)", "urlread(['file://' f])"})
    EXPECT_EQ(c(code), error) << code;
  expectTrue(c, {
                    "[id, m] = fopen(f); id == -1 && contains(m, 'part of the program') + contains(m, 'no text')",
                    "[ok, m, id] = copyfile(f, r); ~ok && contains(m, f) && strcmp(id, 'EigenKleid:toolbox:builtIn')",
                    "numel(dir(r)) == 4",
                });
  EXPECT_EQ(c("fileread([t '/stats/none.m'])"), "error EigenKleid:fileread:cannotOpenFile");
}

TEST_F(Toolbox, NothingChanges) {
  c("x = 1; tar([r '/a.tar'], [r '/note.txt']);");
  c("zip([r '/a.zip'], [r '/note.txt']);");  // an error in a build without archives
  const std::string error = "error EigenKleid:toolbox:readOnly";
  for (const char* code : {"mkdir(t, 'new')",
                           "mkdir([t '/a/b'])",
                           "mkdir(t)",
                           "delete(f)",
                           "delete([t '/stats/*'])",
                           "rmdir([t '/stats'], 's')",
                           "rmdir(t)",
                           "movefile(f, r)",
                           "movefile([r '/note.txt'], t)",
                           "copyfile([r '/note.txt'], [t '/stats'])",
                           "copyfile([r '/note.txt'], n)",
                           "save(n, 'x')",
                           "imwrite(1, [t '/a.png'])",
                           "audiowrite([t '/a.wav'], 0, 8000)",
                           "savepath([t '/pathdef.m'])",
                           "zip([t '/a.zip'], [r '/note.txt'])",
                           "unzip([r '/a.zip'], t)",
                           "tar([t '/a.tar'], [r '/note.txt'])",
                           "untar([r '/a.tar'], t)",
                           "diary([t '/d.txt'])",
                           "gzip([r '/note.txt'], t)"})
    EXPECT_EQ(c(code), error) << code;
  for (const char* code : {"rename(f, [r '/a.m'])", "rename([r '/note.txt'], n)"})
    EXPECT_EQ(c(code), "error EigenKleid:rename:failed") << code;
  for (const char* code : {"writelines(\"a\", n)", "dlmwrite(n, 1)", "writematrix(1, n)", "fileattrib(f, '+w')"})
    EXPECT_EQ(c(code).substr(0, 16), "error EigenKleid") << code;
  EXPECT_EQ(c("cd(t)"), "error EigenKleid:cd:NonExistentFolder");
  expectTrue(c, {
                    "[id, m] = fopen(n, 'w'); id == -1 && ~isempty(m)",
                    "[id, m] = fopen(f, 'r+'); id == -1 && ~isempty(m)",
                    "[ok, m, id] = mkdir(t, 'new'); ~ok && ~isempty(m) && strcmp(id, 'EigenKleid:toolbox:readOnly')",
                    "strcmp(fileread([r '/note.txt']), 'text') && isfile(f)",
                });
}

TEST_F(Toolbox, StackAndHiddenFunctions) {
  expectTrue(c, {
                    "try, knnsearch(1); catch e, end, k = strcmp({e.stack.name}, 'knnsearch'); "
                    "any(k) && strcmp(e.stack(find(k, 1)).file, f)",
                    "isequal(which('knnsearch', '-all'), {f}) && isequal(which('-all', 'no_such_name'), cell(0, 0))",
                });
  // A file on the search path comes first, and which -all also gives what it hides.
  const fs::path mine = root / "mine";
  fs::create_directories(mine);
  std::ofstream(mine / "knnsearch.m") << "function y = knnsearch(), y = 7; end\n";
  std::ofstream(mine / "sin.m") << "function y = sin(), y = 8; end\n";
  expectTrue(c, {
                    "warning('off', 'all'); addpath([r '/mine']); knnsearch() == 7 && strcmp(which('knnsearch'), [r "
                    "'/mine/knnsearch.m'])",
                    "isequal(which('knnsearch', '-all'), {[r '/mine/knnsearch.m']; f})",
                    "isequal(which('sin', '-all'), {[r '/mine/sin.m']; ['built-in (' t '/matlab/math/sin.m)']})",
                    "exist('sin') == 2 && exist('sin', 'builtin') == 5",
                });
  EXPECT_EQ(c("ischar(which('sin', 'builtin'))"), "logical 1x1 1");
  // A function of the host program is in no folder.
  c.q.in.addFunction("hostfunction",
                     [](EigenKleid::Interpreter<>&, std::vector<Array>&, int) { return std::vector<Array>(); });
  EXPECT_EQ(c("strcmp(which('hostfunction'), 'built-in (hostfunction)')"), "logical 1x1 1");
}

// Every function of the library has a file in the folder, which its name leads to.
TEST_F(Toolbox, AllFunctionsHaveFiles) {
  for (const std::string& n : c.q.in.parsedScriptFunctions()) {
    const std::string file = c.q.in.libraryFile(n);
    ASSERT_FALSE(file.empty()) << n;
    EXPECT_TRUE(EigenKleid::files::fs::exists(file, *std::make_unique<std::error_code>())) << file;
  }
  for (const std::string& n : c.q.in.builtinNames()) EXPECT_FALSE(c.q.in.libraryFile(n).empty()) << n;
}

}  // namespace

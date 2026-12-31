// Input of the user, the diary, the profiler, publish and tar files.
// SPDX-License-Identifier: MPL-2.0
#include "InterpTest.h"

namespace fs = std::filesystem;

namespace {

struct Folder : Classes {
  fs::path path = fs::temp_directory_path() / ("eigenkleid_system_" + std::to_string(std::random_device{}()));
  std::vector<std::string> answers;
  std::string asked;

  Folder() {
    fs::create_directories(path);
    q.in.setVar("d", Array::chars(path.generic_string()));
  }
  ~Folder() { fs::remove_all(path); }
  void answer(std::vector<std::string> lines) {
    std::reverse(lines.begin(), lines.end());
    answers = std::move(lines);
    q.in.setLineReader([this](const std::string& prompt, std::string& line) {
      asked += prompt;
      if (answers.empty()) return false;
      line = answers.back();
      answers.pop_back();
      return true;
    });
  }
  std::string read(const std::string& name) const {
    std::ifstream f(path / name, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
  }
};

TEST(System, Input) {
  Folder c;
  EXPECT_EQ(c("input('x')"), "error EigenKleid:input:noUser");
  c.answer({"42", "hello w", "", "", "[1 2; 3 4];", "aa + 1", "1 +", "7", "y = 3", "b == 2"});
  EXPECT_EQ(c("input('n? ')"), "double 1x1 42");
  EXPECT_EQ(c("strcmp(input('s? ', 's'), 'hello w')"), "logical 1x1 1");
  EXPECT_EQ(c("input('')"), "double 0x0");
  EXPECT_EQ(c("input('', 's')"), "char 0x0");
  EXPECT_EQ(c("input('')"), "double 2x2 1 3 2 4");
  // The answer sees the variables of the function that asks.
  c("function r = el_asks(), aa = 5; r = input('v? '); end");
  EXPECT_EQ(c("el_asks"), "double 1x1 6");
  EXPECT_EQ(c("input('')").substr(0, 5), "error");
  EXPECT_EQ(c("input('')"), "double 1x1 7");
  EXPECT_EQ(c("input('') + y"), "double 1x1 6");
  EXPECT_EQ(c("b = 2; input('')"), "logical 1x1 1");
  EXPECT_EQ(c("input('')"), "error EigenKleid:input:end");
  EXPECT_EQ(c.asked, "n? s? v? ");
  EXPECT_EQ(c("input('a', 'b')"), "error EigenKleid:input:badInput");
  EXPECT_EQ(c("input(3)"), "error EigenKleid:input:badInput");
}

TEST(System, MenuAndKeyboard) {
  Folder c;
  c.answer({"2", "9", "z = 4;", "error('x')", "z = z + 1;", "return", "z = 0;"});
  EXPECT_EQ(c("menu('Title', 'a', 'b')"), "double 1x1 2");
  EXPECT_EQ(c.q.out.substr(0, 24), "Title\n  [ 1] a\n  [ 2] b\n");
  EXPECT_EQ(c("menu('T', {'a', 'b', 'c'})"), "double 1x1 0");
  EXPECT_EQ(c("keyboard; z"), "double 1x1 5");
  EXPECT_NE(c.q.err.find("error: x"), std::string::npos);
  EXPECT_EQ(c.answers.size(), 1u);
  EXPECT_EQ(c("menu('T')").substr(0, 5), "error");
}

TEST(System, Diary) {
  Folder c;
  c.answer({"3"});
  EXPECT_EQ(c("[s, f] = diary; ~s && strcmp(f, 'diary')"), "logical 1x1 1");
  c.q.in.eval("disp('before'); f = fullfile(d, 'log.txt'); diary(f); x = 5");
  c.q.in.eval("t = evalc('disp(9)'); warning('attention'); input('n? '); fprintf('abc\\n'); diary off; y = 6");
  const std::string first = c.read("log.txt");
  EXPECT_EQ(first, "x =\n\n     5\n\nWarning: attention\nn? 3\nabc\n") << first;
  c.q.in.eval("diary on; fprintf('more\\n'); diary; fprintf('no\\n');");
  EXPECT_EQ(c.read("log.txt"), first + "more\n");
  EXPECT_EQ(c("[s, g] = diary; ~s && strcmp(f, g)"), "logical 1x1 1");
  EXPECT_EQ(c("diary(fullfile(d, 'no', 'x'))"), "error EigenKleid:diary:cannotWrite");
  EXPECT_NE(c.q.out.find("no\n"), std::string::npos);
}

TEST(System, Clipboard) {
  Folder c;
  EXPECT_EQ(c("clipboard('copy', 'abc'); isequal(clipboard('paste'), 'abc')"), "logical 1x1 1");
  EXPECT_EQ(c("clipboard('copy', [1 2; 3 4]); isequal(clipboard('paste'), '[1 2;3 4]')"), "logical 1x1 1");
  std::string held = "from outside";
  c.q.in.setClipboard([&](bool copy, std::string& text) { (copy ? held : text) = copy ? text : held; });
  EXPECT_EQ(c("s = clipboard('paste'); clipboard('copy', 'new'); isequal(s, 'from outside')"), "logical 1x1 1");
  EXPECT_EQ(held, "new");
}

TEST(System, Profile) {
  Folder c;
  c("function r = el_fact(n), if n < 2, r = 1; else, r = n * el_fact(n - 1); end, end");
  c("function r = el_twice(), pause(0.02); r = el_fact(3) + el_fact(2); end");
  expectTrue(
      c, {
             "profile on; a = strcmp(profile('status').ProfilerStatus, 'on'); el_twice; el_twice; profile off; a && "
             "strcmp(profile('status').ProfilerStatus, 'off')",
             "p = profile('info'); t = p.FunctionTable; isequal({t.FunctionName}, {'el_twice', 'el_fact'}) && "
             "isequal([t.NumCalls], [2 10]) && isequal([t.IsRecursive], [false true])",
             "isempty(t(1).Parents) && isequal(t(1).Children, 2) && isequal(t(2).Parents, [1 2]) && "
             "isequal(t(2).Children, "
             "2)",
             "t(1).TotalTime >= 0.04 && t(2).TotalTime <= t(1).TotalTime",
             "h = p.Hierarchical; isequal(size(h), [1 1]) && h.Index == 1 && h.NumCalls == 2 && h.Children.NumCalls == "
             "4 && "
             "h.SelfTime + h.Children.TotalTime - h.TotalTime < 1e-9",
             "s = evalc('profshow(p, 1)'); contains(s, 'el_twice') && ~contains(s, 'el_fact')",
             // The table can be cleared by a function that it counts.
             "profile on; f = @() profile('clear'); f(); g = @(x) x; g(1); profile off; q = profile('info'); "
             "isequal({q.FunctionTable.FunctionName}, {'@(x)x'})",
             "profile clear; q = profile('info'); isequal(size(q.FunctionTable), [0 1]) && "
             "isequal(size(q.Hierarchical), [0 "
             "1])",
         });
  EXPECT_EQ(c("profile('foo')"), "error EigenKleid:profile:badAction");
}

TEST(System, Publish) {
  Folder c;
  std::ofstream(c.path / "page.m")
      << "%% My *first* page\n% Some |code| and <https://a.b/c a link> & more.\n%\n% * one\n"
         "% * two\n%\n%   x  <  y\nq = 1;\n%% Second\nq = el_add(q) % shown\n\n"
         "%% Third\nerror('broken -- here');\n%% Never\nq = 100;\n"
         "function r = el_add(x)\nr = x + 1;\nend\n";
  EXPECT_EQ(c("p = publish(fullfile(d, 'page.m')); isequal(p, fullfile(d, 'html', 'page.html')) && q == 2"),
            "logical 1x1 1");
  const std::string s = c.read("html/page.html");
  for (const char* part :
       {"<title>My *first* page</title>", "<h1 id=\"s1\">My <b>first</b> page</h1>",
        "<p>Some <code>code</code> and <a href=\"https://a.b/c\">a link</a> &amp; more.</p>",
        "<ul>\n<li>one</li>\n<li>two</li>\n</ul>", "<pre>x  &lt;  y</pre>", "<pre class=\"code\">q = 1;</pre>",
        "<li><a href=\"#s2\">Second</a></li>", "<pre class=\"output\">q =\n\n     2</pre>",
        "<pre class=\"output\">error: broken -- here</pre>"})
    EXPECT_NE(s.find(part), std::string::npos) << part << "\n" << s;
  EXPECT_EQ(c("isequal(grabcode(p), fileread(fullfile(d, 'page.m')))"), "logical 1x1 1");
  EXPECT_EQ(c("publish(fullfile(d, 'page.m'), 'catchError', false)").substr(0, 5), "error");
  EXPECT_EQ(
      c("q = 0; publish(fullfile(d, 'page.m'), struct('evalCode', false, 'outputDir', fullfile(d, 'o'))); q == 0 && "
        "isfile(fullfile(d, 'o', 'page.html'))"),
      "logical 1x1 1");
  EXPECT_EQ(c("publish(fullfile(d, 'none.m'))"), "error EigenKleid:publish:badInput");
  EXPECT_EQ(c("publish(fullfile(d, 'page.m'), 'pdf')"), "error EigenKleid:publish:badInput");
}

#ifdef EIGENKLEID_WITH_ARCHIVES
TEST(System, TarFiles) {
  Folder c;
  const std::string longName(120, 'n');
  c.q.in.setVar("n", Array::chars(longName));
  c("cd(d); mkdir('s'); mkdir('s/e'); w = @(f, t) el_write(f, t)");
  c("function el_write(f, t), h = fopen(f, 'w'); fwrite(h, t); fclose(h); end");
  c("w('a.txt', 'hi'); w('s/b.txt', repmat('x', 1, 1000)); w(['s/' n], 'long'); w('s/zero', '')");
  expectTrue(
      c,
      {
          "l = tar('x.tar', {'a.txt', 's'}); isequal(l, {'a.txt'; 's/'; 's/b.txt'; 's/e/'; ['s/' n]; 's/zero'})",
          "k = untar('x.tar', 'o'); isequal(k, l) && isequal(fileread('o/a.txt'), 'hi') && "
          "numel(fileread('o/s/b.txt')) "
          "== 1000 && isequal(fileread(['o/s/' n]), 'long') && isempty(fileread('o/s/zero')) && isfolder('o/s/e')",
          "tar('y.tgz', '*.txt'); k = untar('y.tgz', 'p'); isequal(k, {'a.txt'}) && isequal(fileread('p/a.txt'), 'hi')",
          "tar('z', 'b.txt', 's'); isequal(untar('z.tar', 'q'), {'b.txt'})",
          "f = fopen('y.tgz'); b = fread(f, 2); fclose(f); isequal(b, [31; 139])",
          "l = dir(d); ~any(contains({l.name}, '.part'))",
      });
  fs::permissions(c.path / "a.txt", fs::perms::owner_exec, fs::perm_options::add);
  c("tar('run.tar', 'a.txt'); untar('run.tar', 'run')");
  EXPECT_NE(fs::status(c.path / "run" / "a.txt").permissions() & fs::perms::owner_exec, fs::perms::none);
  EXPECT_EQ(c("untar('none.tar')"), "error EigenKleid:untar:fileNotFound");
  EXPECT_EQ(c("tar('w.tar', 'nofile')"), "error EigenKleid:tar:fileNotFound");
  EXPECT_FALSE(fs::exists(c.path / "w.tar"));
  // Names outside of the folder, and damaged files.
  const auto entry = [&](std::string name, char type, const std::string& data) {
    std::string h(512, '\0');
    h.replace(0, name.size(), name);
    h.replace(100, 7, "0000644");
    char size[24];
    std::snprintf(size, sizeof size, "%011zo", data.size());
    h.replace(124, 11, size);
    h[156] = type;
    h.replace(257, 5, "ustar");
    h.replace(263, 2, "00");
    h.replace(148, 8, 8, ' ');
    unsigned sum = 0;
    for (const char x : h) sum += static_cast<unsigned char>(x);
    std::snprintf(size, sizeof size, "%06o", sum);
    h.replace(148, 6, size);
    h[154] = '\0';
    return h + data + std::string((512 - data.size() % 512) % 512, '\0');
  };
  const auto put = [&](const std::string& s) { std::ofstream(c.path / "bad.tar", std::ios::binary) << s; };
  for (const char* name : {"../evil", "/evil", "s/../../evil"}) {
    put(entry(name, '0', "x"));
    EXPECT_EQ(c("untar('bad.tar', 'r')"), "error EigenKleid:untar:badName") << name;
  }
  EXPECT_FALSE(fs::exists(c.path / "evil"));
  put(entry("PaxHeader", 'x', "17 path=dir/name\n") + entry("short", '0', "pax") + entry("link", '2', ""));
  EXPECT_EQ(c("isequal(untar('bad.tar', 'r'), {'dir/name'}) && isequal(fileread('r/dir/name'), 'pax')"),
            "logical 1x1 1");
  EXPECT_NE(c.q.err.find("1 links or devices"), std::string::npos);
  std::string broken = entry("a", '0', "data");
  broken[0] = 'b';
  put(broken);
  EXPECT_EQ(c("untar('bad.tar', 'r')"), "error EigenKleid:archive:badData");
  put(entry("a", '0', std::string(2000, 'x')).substr(0, 1500));
  EXPECT_EQ(c("untar('bad.tar', 'r')"), "error EigenKleid:archive:badData");
  c("cd('/')");
}
#endif

TEST(System, PlansAndCommands) {
  Folder c;
  expectTrue(c,
             {
                 "a = fftw('planner'); b = fftw('planner', 'measure'); isequal({a, b, fftw('planner')}, {'estimate', "
                 "'estimate', 'measure'})",
                 "fftw('threads', 2); fftw('threads') == 2 && isempty(fftw('dwisdom')) && isempty(fftw('swisdom', ''))",
                 "[s, t] = dos('echo hi'); ispc || s == 1 && isempty(t)",
             });
  for (const char* s : {"fftw(3)", "fftw('invalid')", "fftw('planner', 'invalid')", "fftw('planner', 2)",
                        "fftw('dwisdom', 'invalid')", "fftw('threads', -3)", "profshow(struct(), -1)"})
    EXPECT_NE(c(s).find(":badInput"), std::string::npos) << s;
}

}  // namespace

// Each source file names its license in a line of its own, the second or the third one, where tools look for it.
TEST(Source, FilesNameTheirLicense) {
  const fs::path root = fs::path(EIGENKLEID_CLASS_DIR).parent_path().parent_path();
  size_t count = 0;
  const auto check = [&](const fs::path& file) {
    const std::string end = file.extension().string();
    if (end != ".h" && end != ".cpp" && end != ".mm") return;
    ++count;
    std::ifstream in(file);
    std::string line;
    bool found = false;
    for (int k = 1; k <= 3 && std::getline(in, line); ++k)
      found = found || (k > 1 && (line == "// SPDX-License-Identifier: MPL-2.0" ||
                                  line == "/* SPDX-License-Identifier: MPL-2.0 */"));
    EXPECT_TRUE(found) << file << ": line 2 or 3 must be // SPDX-License-Identifier: MPL-2.0";
  };
  check(root / "EigenKleid.h");
  for (const char* folder : {"EigenKleid", "src", "cli", "tests", "bench", "fuzz"})
    for (const auto& e : fs::recursive_directory_iterator(root / folder)) check(e.path());
  EXPECT_GT(count, 200u);
}

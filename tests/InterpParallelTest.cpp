// Interpreter<Config>: workers and gpuArray, where the corpus cannot check them.
// SPDX-License-Identifier: MPL-2.0
#include <atomic>
#include <random>
#include <thread>

#include "InterpTest.h"

namespace {

TEST(Interp, Spmd) {
  EXPECT_EQ(run("a = 2; spmd, x = a + 1; end; y = x{1}; spmd, x = x * 2; end; [y, x{1}, x{end}]"), "double 1x3 3 6 6");
}

#ifndef _WIN32
// The default size of a pool.
TEST(Interp, WorkersFromTheEnvironment) {
  const char* old = std::getenv("EIGENKLEID_WORKERS");
  const std::string before = old ? old : "";
  const auto workers = [](const char* value) {
    setenv("EIGENKLEID_WORKERS", value, 1);
    return run("c = parcluster; c.NumWorkers");
  };
  EXPECT_EQ(workers("3"), "double 1x1 3");
  const std::string cores = "double 1x1 " + std::to_string(std::max(1u, std::thread::hardware_concurrency()));
  for (const char* bad : {"", "0", "-2", "many", "3x"}) EXPECT_EQ(workers(bad), cores) << bad;
  if (old)
    setenv("EIGENKLEID_WORKERS", before.c_str(), 1);
  else
    unsetenv("EIGENKLEID_WORKERS");
}
#endif

TEST(Interp, ParallelFutures) {
  Classes c;
  expectTrue(
      c,
      {
          "isempty(gcp('nocreate'))",
          "p = parpool(3); p.NumWorkers == 3 && p.Connected && isa(p, 'parallel.ProcessPool')",
          "f = parfeval(p, @(x, y) deal(x + y, x * y), 2, 3, 4); [a, b] = fetchOutputs(f); isequal([a b], [7 12])",
          "strcmp(f.State, 'finished') && f.Read",
          "for k = 1:6, F(k) = parfeval(@(x) x ^ 2, 1, k); end; isequal(fetchOutputs(F)', (1:6) .^ 2)",
          "t = 0; for k = 1:6, G(k) = parfeval(@(x) 10 * x, 1, k); end; for k = 1:6, [n, v] = fetchNext(G); t = t + (v "
          "== "
          "10 * n); end; t == 6",
          "e = parfeval(@() error('my:id', 'oops %d', 3), 0); wait(e); strcmp(e.Error.message, 'oops 3')",
          "try, fetchOutputs(e); r = false; catch q, r = strcmp(q.identifier, 'my:id'); end; r",
          "s = p.ValueStore; put(s, 'u', 5); fetchOutputs(parfeval(@() cell2mat(get(getCurrentValueStore(), 'u')) + 1, "
          "1)) == 6",
          "isKey(s, 'u') && ~isKey(s, 'v')",
          "w = parfevalOnAll(@() put(getCurrentValueStore(), 'w', 1), 0); wait(w); numel(w) == 3 && "
          "isequal(s.get('w'), {1}) && isequal(p, gcp())",
          "parallel.internal.pool.isPoolWorker() == false && fetchOutputs(parfeval(@() "
          "parallel.internal.pool.isPoolWorker(), 1))",
          "D = parallel.pool.DataQueue; n = 0; afterEach(D, @(v) assignin('base', 'n', evalin('base', 'n') + v)); "
          "parfor k "
          "= 1:10, send(D, k); end; n == 55",
          "x = Acc.make(2); y = fetchOutputs(parfeval(@(a) a.total + 1, 1, x)); y == x.total + 1",
          "z = fetchOutputs(parfeval(@(a) setfield(struct(), 'o', a), 1, x)); isa(z.o, 'Acc') && z.o ~= x && z.o.total "
          "== "
          "x.total",
          "g = 3; h = @(v) v * g; fetchOutputs(parfeval(@(u) u(2), 1, h)) == 6",
          "r1 = fetchOutputs(parfeval(@() rand(1, 3), 1)); ~isequal(r1, rand(1, 3))",
          "tic; L = parfeval(@() pause(1000), 0); cancel(L); delete(p); toc < 300 && isempty(gcp('nocreate'))",
      });
  EXPECT_EQ(c("parpool(0)"), "error Eigenkleid:parpool:badInput");
}

TEST(Interp, ClassFromStructInWorkers) {
  Classes c;
  c("p = parpool(2);");
  expectTrue(c, {
                    "b = StructCase('y', 1); strcmp(fetchOutputs(parfeval(@(x) getName(x), 1, b)), 'y')",
                    "n = cell(1, 4); parfor k = 1:4, n{k} = getName(b); end; isequal(n, {'y', 'y', 'y', 'y'})",
                    "r = fetchOutputs(parfeval(@(x) rename(x, 'r'), 1, b)); isequal(both(r), {'own', 'r', [1 7]})",
                    "isequal(fetchOutputs(parfeval(@(x) isequal(x, StructCase('y', 1)), 1, b)), true)",
                    // The class is known only to the worker.
                    "q = fetchOutputs(parfeval(@() StructCopy(8), 1)); count(q) == 8 && count(StructCopy(q)) == 9",
                    "f = counter(q); fetchOutputs(parfeval(@(g, x) g(x), 1, f, q)) == 8",
                });
  c("delete(p);");
}

TEST(Interp, PoolInsideWorker) {
  Quiet q;
  q.in.eval("p = parpool(2);");
  q.in.eval(
      "function r = inner(n), q = parpool(2); r = 0; parfor k = 1:n, r = r + k; end; r = r + q.NumWorkers; "
      "delete(q); end");
  EXPECT_EQ(interp::repr(q.in.eval("fetchOutputs(parfeval(@inner, 1, 10))")), "double 1x1 57");
  q.in.eval("delete(p);");
}

TEST(Interp, ParallelLoops) {
  Classes c;
  c("p = parpool(4);");
  expectTrue(
      c,
      {
          "k0 = 10; x = zeros(1, 20); s = 0; q = {}; parfor i = 1:20, t = i ^ 2; x(i) = t + k0; s = s + i; q{i} "
          "= i; end; "
          "isequal(x, (1:20) .^ 2 + 10) && s == 210 && isequal(q, num2cell(1:20))",
          "A = rand(5, 12); B = zeros(5, 12); v = []; m = Inf; parfor (j = 1:12, 3), B(:, j) = 2 * A(:, j); v = "
          "[v, j]; m = "
          "min(m, A(1, j)); end; isequal(B, 2 * A) && isequal(v, 1:12) && m == min(A(1, :))",
          "r = struct('a', {}); parfor i = 2:5, r(i - 1).a = i; end; isequal([r.a], 2:5)",
          "u = ones(1, 6); parfor i = 1:6, if i > 3, u(i) = u(i) + i; end, end; isequal(u, [1 1 1 5 6 7])",
          "M = eye(2); parfor i = 1:7, M = M * [1 1; 0 1]; end; isequal(M, [1 7; 0 1])",
          "try, parfor i = 1:9, if i > 3, error('a:b', 'bad %d', i); end, end; ok = false; catch e, ok = "
          "strcmp(e.identifier, 'a:b'); end; ok",
          // Bodies that cannot be split run in order.
          "f = 1; g = zeros(1, 6); g(1) = 1; parfor i = 2:6, g(i) = g(i - 1) + 1; end; isequal(g, 1:6)",
          "n = 0; parfor i = 1:10, if i > 4, break; end, n = n + 1; end; n == 4",
          "spmd, w = spmdIndex; t = spmdPlus(w); l = spmdCat(w, 2); if w == 1, spmdSend(magic(3), 2); elseif w "
          "== 2, g = "
          "spmdReceive(1); end, end; w{3} == 3 && t{1} == 10 && isequal(l{2}, 1:4) && isequal(g{2}, magic(3))",
          "spmd, w = 2 * w; end; numel(w) == 4 && w{4} == 8",
          "spmd (2), z = spmdSize; end; numel(z) == 2 && z{1} == 2",
          "try, spmd, if spmdIndex == 2, error('c:d', 'x'); end, spmdBarrier; end; ok = false; catch e, ok = "
          "strcmp(e.identifier, 'c:d'); end; ok",
          "localscript; a = zeros(1, 4); parfor i = 1:4, a(i) = lh(i); end; isequal(a, [3 5 7 9]) && lq == 6",
          "c = Composite(3); for k = 1:3, c{k} = 10 * k; end; C = parallel.pool.Constant(c); spmd (3), z = C.Value + "
          "1; "
          "end; isequal([z{:}], [11 21 31])",
          "st = p.ValueStore; st('a') = 4; st('a') == 4",
          "L = [1 2; 3 4]; M = L; parfor i = 1:6, L = [1 i; i 1] * L; end; for i = 1:6, M = [1 i; i 1] * M; end; "
          "isequal(L, "
          "M)",
          // A variable that is read before it is assigned needs the iterations in order.
          "w = 5; y = 0; parfor i = 1:4, y = y + w; w = i; end; w == 4 && y == 11",
          "o = zeros(1, 4); parfor i = 1:4, if mod(i, 2), t = i; else, t = -i; end, o(i) = t; end; isequal(o, [1 -2 3 "
          "-4])",
          // Distributed arrays: each worker gets its part of the whole.
          "spmd, c = codistributor1d(2, codistributor1d.unsetPartition, [3 10]); g = globalIndices(c, 2); end; c = "
          "c{1}; "
          "isequal(c.Partition, [3 3 2 2]) && isequal(g{3}, 7:8) && isequal([g{:}], 1:10)",
          "M = magic(10); d = distributed(M); spmd, x = getLocalPart(d); t = spmdPlus(sum(x(:)), 1); end; "
          "isequal(gather(d), M) && isequal([x{:}], M) && isequal(size(x{4}), [10 2]) && t{1} == 5050",
          "v = Composite(); for k = 1:4, v{k} = M(g{k}, :); end; d = distributed(v, 1); isequal(gather(d), M)",
          "isa(d + 1, 'distributed') && isequal(gather(d' * d + 1), M' * M + 1) && isequal(gather(sortrows(d)), "
          "sortrows(M)) && isequal(size(d), [10 10]) && gather(d(end, 1)) == M(end, 1)",
          "s = distributed(speye(5)); spmd, w = issparse(getLocalPart(s)); end; w{2} && issparse(s)",
          "try, codistributor1d(2, [1 2], [3 10]); ok = false; catch e, ok = true; end; ok",
          "try, spmd (2), getLocalPart(d); end; ok = false; catch e, ok = true; end; ok",
          "delete(p); isempty(gcp('nocreate'))",
          "d = distributed(1:3); spmd, x = getLocalPart(d); end; isequal(x{1}, 1:3)",
          "isequal([exist('distributed', 'class') exist('codistributor1d', 'class') exist('nosuch', 'class')], [8 8 "
          "0])",
      });
}

TEST(Interp, ParallelHostFunctions) {
  Quiet q;
  q.in.addFunction("twice", [](Eigenkleid::Interpreter<>&, std::vector<Array>& a, int) {
    return std::vector<Array>{Array::scalar(2 * a[0].scalarDouble())};
  });
  q.in.eval("p = parpool(2); x = zeros(1, 5); parfor i = 1:5, x(i) = twice(i); end; delete(p);");
  EXPECT_EQ(interp::repr(q.in.eval("x")), "double 1x5 2 4 6 8 10");
}

// Tasks that never end by themselves.
struct PoolEnd : ::testing::Test {
  Quiet q;
  using Clock = std::chrono::steady_clock;
  Clock::time_point start = Clock::now();
  const std::string file =
      (std::filesystem::temp_directory_path() / ("eigenkleid_pool_" + std::to_string(std::random_device{}()))).string();

  void SetUp() override {
    // forever stops only by force; tidy needs a moment and writes a file.
    q.in.eval(
        "function forever(), while true, end, end\n"
        "function r = on(), r = true; end\n"
        "function tidy(f), for k = 1:20, pause(0.01); end, fclose(fopen(f, 'a')); end\n"
        "function guarded(f), c = onCleanup(@() tidy(f)); forever(); end\n"
        "function stubborn(), c = onCleanup(@forever); forever(); end\n"
        "function r = inner(), q = parpool(2); r = 0; parfor k = 1:2, forever(); end, end");
    q.in.setVar("f", Array::chars(file));
  }
  void TearDown() override {
    EXPECT_LT(std::chrono::duration<double>(Clock::now() - start).count(), 60);
    std::filesystem::remove(file);
  }
  void yes(const std::string& code) { EXPECT_EQ(interp::repr(q.in.eval(code)), "logical 1x1 1") << code; }
  std::string errorOf(const std::string& code) {
    try {
      q.in.eval(code);
    } catch (const Eigenkleid::Error& e) {
      return e.identifier();
    }
    return "";
  }
};

TEST_F(PoolEnd, CancelStopsEveryLoop) {
  q.in.eval("p = parpool(2);");
  for (const char* task :
       {"@forever", "@() eval('for k = 1:1e15, end')", "@() eval('while on(), end')",
        "@() arrayfun(@(x) numel(num2str(x)), 1:1e6)", "@() cellfun(@(x) numel(num2str(x)), num2cell(1:1e6))",
        "@() pause(1000)", "@() eval('while true, try, pause(0.001); catch, end, end')",
        "@() fminsearch(@(x) rand, 1, optimset('MaxIter', Inf, 'MaxFunEvals', Inf, 'TolX', 0, 'TolFun', 0))",
        "@() eval('for k = 1:9, parfeval(@() pause(1000), 0); end')", "@inner"}) {
    q.in.eval("F = parfeval(" + std::string(task) + ", 0); wait(F, 'running'); pause(0.05); cancel(F); wait(F);");
    yes("strcmp(F.Error.identifier, 'Eigenkleid:parallel:cancelled') && strcmp(F.State, 'finished')");
    yes("fetchOutputs(parfeval(@() 7, 1)) == 7");  // the worker goes on
  }
  // Only the task of the future ends.
  yes("A = parfeval(@() eval('pause(0.5); r = 3;'), 0); B = parfeval(@forever, 0); C = parfeval(@() 5, 1); cancel(B); "
      "wait([A B C]); isempty(A.Error) && ~isempty(B.Error) && fetchOutputs(C) == 5");
  // The pool closes while tasks run and wait.
  q.in.eval("for k = 1:6, G(k) = parfeval(@forever, 0); end, pause(0.05); delete(p);");
  yes("isempty(gcp('nocreate'))");
  EXPECT_EQ(q.err, "");
}

TEST_F(PoolEnd, CleanupTasksRun) {
  q.in.eval("p = parpool(2); F = parfeval(@guarded, 0, f); wait(F, 'running'); pause(0.05); cancel(F); wait(F);");
  EXPECT_TRUE(std::filesystem::exists(file)) << "cancel";
  std::filesystem::remove(file);
  q.in.eval("F = parfeval(@guarded, 0, f); wait(F, 'running'); pause(0.05); delete(p);");
  EXPECT_TRUE(std::filesystem::exists(file)) << "delete";
  std::filesystem::remove(file);
  {
    Quiet other;  // the end of the interpreter
    other.in.eval(
        "function tidy(f), for k = 1:20, pause(0.01); end, fclose(fopen(f, 'a')); end\n"
        "function guarded(f), c = onCleanup(@() tidy(f)); while true, end, end");
    other.in.setVar("f", Array::chars(file));
    other.in.eval("p = parpool(1); F = parfeval(@guarded, 0, f); wait(F, 'running'); pause(0.05);");
  }
  EXPECT_TRUE(std::filesystem::exists(file)) << "end of the interpreter";
}

// A part of a block that waits for a busy worker does not hold the block after an error.
TEST_F(PoolEnd, PartsThatDidNotStart) {
  q.in.eval("p = parpool(2); F = parfeval(@forever, 0); wait(F, 'running');");
  EXPECT_EQ(errorOf("spmd, error('a:b', 'x'); end"), "a:b");
  EXPECT_EQ(errorOf("parfor k = 1:4, error('a:b', 'x'); end"), "a:b");
  yes("strcmp(F.State, 'running')");
  q.in.eval("cancel(F); wait(F); n = 0; parfor k = 1:4, n = n + k; end");
  yes("n == 10");
}

TEST_F(PoolEnd, OneErrorStopsTheOthers) {
  q.in.eval("p = parpool(3);");
  EXPECT_EQ(errorOf("parfor k = 1:3, if k == 2, error('a:b', 'x'); end, forever(); end"), "a:b");
  EXPECT_EQ(errorOf("spmd, if spmdIndex == 2, error('a:b', 'x'); end, forever(); end"), "a:b");
  EXPECT_EQ(errorOf("spmd, if spmdIndex == 2, error('a:b', 'x'); end, spmdBarrier; end"), "a:b");
  // An error on the client while the workers work.
  EXPECT_EQ(errorOf("D = parallel.pool.DataQueue; afterEach(D, @(v) error('c:d', 'y')); parfor k = 1:3, if k == 1, "
                    "send(D, 1); end, guarded(f); end"),
            "c:d");
  EXPECT_TRUE(std::filesystem::exists(file));
  yes("s = 0; parfor k = 1:9, s = s + k; end, s == 45");
  q.in.eval("delete(p);");
}

// The first request of the user waits for the cleanup tasks of the workers, the second one stops them.
TEST_F(PoolEnd, InterruptOfTheClient) {
  q.in.eval("p = parpool(2);");
  const auto run = [&](const std::string& code, bool twice) {
    std::atomic<bool> ended{false};
    std::thread user([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
      const auto asked = Clock::now();
      while (!ended) {
        q.in.requestInterrupt();
        if (twice && Clock::now() - asked > std::chrono::milliseconds(600)) q.in.interruptCleanups();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
    });
    const std::string id = errorOf(code);
    ended = true;
    user.join();
    return id;
  };
  EXPECT_EQ(run("parfor k = 1:2, guarded(f); end", false), "Eigenkleid:interrupted");
  EXPECT_TRUE(std::filesystem::exists(file));
  const auto before = Clock::now();
  EXPECT_EQ(run("spmd, stubborn(); end", true), "Eigenkleid:interrupted");
  EXPECT_LT(std::chrono::duration<double>(Clock::now() - before).count(), 9);  // less than the limit
  yes("s = 0; parfor k = 1:9, s = s + k; end, s == 45");
  q.in.eval("delete(p);");
}

TEST_F(PoolEnd, LimitsAtTheEnd) {
  using Pool = Eigenkleid::internal::WorkerPool<Eigenkleid::DefaultConfig>;
  struct Limits {
    const double cleanup = Pool::cleanupSeconds, answer = Pool::answerSeconds;
    ~Limits() { Pool::cleanupSeconds = cleanup, Pool::answerSeconds = answer; }
  } limits;
  Pool::cleanupSeconds = 0.3;
  q.in.eval("p = parpool(2); F = parfeval(@stubborn, 0); wait(F, 'running'); pause(0.05); delete(p);");
  EXPECT_EQ(Eigenkleid::Interpreter<>::lostWorkers(), 0);
  EXPECT_EQ(q.err, "");
  // A function of the host program that waits for something else. The other worker must answer in this time, also on a
  // busy computer.
  Pool::answerSeconds = 2;
  static std::atomic<bool> inside, go, over;
  inside = go = over = false;  // also when the test runs again
  q.in.addFunction("block", [](Eigenkleid::Interpreter<>&, std::vector<Array>&, int) {
    inside = true;
    while (!go) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    over = true;
    return std::vector<Array>{};
  });
  q.in.eval("p = parpool(2); F = parfeval(@() block(), 0);");
  // A future runs a little before its function does, and a worker that is not in the function yet can still stop.
  for (int k = 0; k < 6000 && !inside; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  ASSERT_TRUE(inside);
  q.in.eval("delete(p); x = 1;");
  EXPECT_EQ(Eigenkleid::Interpreter<>::lostWorkers(), 1);
  EXPECT_NE(q.err.find("1 worker of the parallel pool does not answer"), std::string::npos) << q.err;
  yes("x == 1 && isempty(gcp('nocreate'))");
  go = true;
  for (int k = 0; k < 1000 && (!over || Eigenkleid::Interpreter<>::lostWorkers()); ++k)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(Eigenkleid::Interpreter<>::lostWorkers(), 0);  // it ended after all
}

// parfor and spmd leave a worker behind when a function of the host program does not return.
TEST_F(PoolEnd, LimitForFunctionsOfTheHost) {
  struct Gate {
    std::atomic<bool> open{false};
    std::atomic<int> inside{0}, left{0};
  };
  std::shared_ptr<Gate> gate;
  const auto renew = [&] {
    gate = std::make_shared<Gate>();
    q.in.addFunction("block", [g = gate](Eigenkleid::Interpreter<>&, std::vector<Array>&, int) {
      ++g->inside;
      while (!g->open) std::this_thread::sleep_for(std::chrono::milliseconds(2));
      ++g->left;
      return std::vector<Array>{};
    });
  };
  const auto finish = [&](int calls) {
    gate->open = true;
    for (int k = 0; k < 2000 && gate->left < calls; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    EXPECT_EQ(gate->left, calls);
    renew();
  };
  q.in.addFunction("brief", [](Eigenkleid::Interpreter<>&, std::vector<Array>& a, int) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    return a;
  });
  renew();
  q.in.setHostFunctionLimit(0.2);
  q.in.eval("p = parpool(3); x = 1:30;");
  yes("y = zeros(1, 30); parfor k = 1:30, y(k) = brief(x(k)); end, isequal(y, x)");

  const char* loop = "z = x; parfor k = 1:30, if k == 7, block(); end, z(k) = x(k) + 1; end";
  EXPECT_EQ(errorOf(loop), "Eigenkleid:parallel:hostFunction");
  yes("isequal(z, x) && contains(lasterr, 'block') && contains(lasterr, '0.2 s')");
  // The other workers go on; spmd needs all of them.
  yes("s = 0; parfor k = 1:30, s = s + brief(k); end, s == 465");
  EXPECT_EQ(errorOf("spmd, w = 1; end"), "Eigenkleid:parallel:hostFunction");
  finish(1);
  yes("spmd, w = spmdPlus(1); end, w{1} == 3");

  EXPECT_EQ(errorOf("spmd, if spmdIndex == 2, block(); end, spmdBarrier; end"), "Eigenkleid:parallel:hostFunction");
  finish(1);
  yes("spmd, w = spmdPlus(1); end, w{1} == 3");

  // Another error comes first.
  q.err.clear();
  EXPECT_EQ(errorOf("spmd, if spmdIndex == 2, block(); else, pause(0.05); error('a:b', 'c'); end, end"), "a:b");
  EXPECT_NE(q.err.find("'block' of the host program still runs"), std::string::npos) << q.err;
  finish(1);

  // An interrupt of the client.
  std::thread user([&, g = gate] {
    while (!g->inside) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    q.in.requestInterrupt();
  });
  EXPECT_EQ(errorOf("parfor k = 1:3, block(); end"), "Eigenkleid:interrupted");
  user.join();
  finish(gate->inside);

  // The end of a pool does not wait for such a call.
  q.in.eval("p2 = 0; F = parfeval(@() block(), 0); wait(F, 'running'); pause(0.3);");
  const auto before = std::chrono::steady_clock::now();
  q.in.eval("delete(p);");
  EXPECT_LT(std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count(), 5);
  EXPECT_EQ(Eigenkleid::Interpreter<>::lostWorkers(), 1);
  finish(1);
  for (int k = 0; k < 1000 && Eigenkleid::Interpreter<>::lostWorkers(); ++k)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  EXPECT_EQ(Eigenkleid::Interpreter<>::lostWorkers(), 0);
}

// Nothing on a worker ends the program of the host.
TEST_F(PoolEnd, ErrorsStayOnTheWorker) {
  q.in.addFunction("strange",
                   [](Eigenkleid::Interpreter<>&, std::vector<Array>&, int) -> std::vector<Array> { throw 42; });
  q.in.eval("p = parpool(2);");
  yes("F = parfeval(@() strange(), 0); wait(F); contains(F.Error.message, 'unknown exception')");
  yes("F = parfeval(@() eval('exit'), 0); wait(F); contains(F.Error.message, 'cannot end the program')");
  yes("try, parfor k = 1:4, strange(); end, ok = false; catch e, ok = contains(e.message, 'unknown exception'); end, "
      "ok");
  yes("try, spmd, strange(); end, ok = false; catch e, ok = contains(e.message, 'unknown exception'); end, ok");
  yes("F = parfeval(@() eval('c = onCleanup(@() strange());'), 0); wait(F); fetchOutputs(parfeval(@() 1, 1)) == 1");
  q.in.eval("delete(p);");
}

TEST_F(PoolEnd, FunctionsOnlyForTheClient) {
  const std::thread::id client = std::this_thread::get_id();
  for (const char* name : {"window", "anywhere"})
    q.in.addFunction(name, [client](Eigenkleid::Interpreter<>&, std::vector<Array>&, int) {
      return std::vector<Array>{Array::logical(std::this_thread::get_id() == client)};
    });
  q.in.setClientOnly("window");
  q.in.eval("p = parpool(2);");
  yes("window() && anywhere() && ~fetchOutputs(parfeval(@anywhere, 1))");
  yes("F = parfeval(@window, 1); wait(F); strcmp(F.Error.identifier, 'Eigenkleid:parallel:clientOnly')");
  q.in.setClientOnly("anywhere");  // also while the pool is open
  EXPECT_EQ(errorOf("parfor k = 1:4, anywhere(); end"), "Eigenkleid:parallel:clientOnly");
  yes("anywhere()");
  q.in.eval("delete(p);");
}

// Functions of the C library with one buffer for all threads, and the settings of rng.
TEST_F(PoolEnd, StateOfTheThreads) {
  yes("p = parpool(4); y = datetime(2001, 1, 1); ok = true(1, 400); parfor k = 1:400, c = clock; d = datestr(now); "
      "ok(k) "
      "= c(1) > 2020 && numel(d) == 20 && year(datetime('now')) > 2020; end, all(ok)");
  yes("rng(5, 'philox'); spmd, rng(spmdIndex, 'threefry'); spmdBarrier; s = rng; t = [double(s.Seed) "
      "strcmp(s.Type, 'threefry')]; end, s0 = rng; isequal([t{:}], [1 1 2 1 3 1 4 1]) && s0.Seed == 5 && "
      "strcmp(s0.Type, 'philox')");
  q.in.eval("delete(p);");
}

TEST(Interp, GpuArrayMatchesCpu) {
  Classes c;
  for (const char* type : {"single", "double"}) {
    EXPECT_EQ(c("[n, bad] = gpucompare('" + std::string(type) + "'); bad"), "char 0x0") << c("sprintf('%s', bad)");
    EXPECT_EQ(c("n > 600"), "logical 1x1 1");
  }
}

// Double values are computed on the device when it supports them, and otherwise on the CPU.
TEST(Interp, GpuArrayDouble) {
  using G = Eigenkleid::internal::GpuArrayObject<Eigenkleid::DefaultConfig>;
  const Eigenkleid::gpu::Backend* b = Eigenkleid::gpu::backend();
  const bool device = b && b->supportsDouble();
  Quiet q;
  q.in.eval("g = gpuArray([1 2; 3 4]); z = gpuArray([1i 2; 3 4]); s = gpuArray(single([1 2; 3 4]));");
  for (const char* code : {"g + 1", "g .* z", "g * g", "z * z", "g * z", "fft(g)", "sum(g)", "g.'", "sqrt(g)", "g > 2",
                           "double(s)", "max(g, 2)"}) {
    const G* r = G::of(q.in.eval(code));
    ASSERT_TRUE(r) << code;
    EXPECT_EQ(r->onDevice(), device) << code;
    EXPECT_EQ(r->cls == Eigenkleid::ClassId::Double, std::string(code) != "g > 2") << code;
  }
  EXPECT_EQ(interp::repr(q.in.eval("underlyingType(g + s) == \"single\" && underlyingType(single(g)) == \"single\"")),
            "logical 1x1 1");
  // These results are wrong in single precision.
  EXPECT_EQ(interp::repr(q.in.eval("e = gpuArray(1 + [0 2^-40]); gather([e(2) - 1 == 2^-40, sum(e) == 2 + 2^-40, "
                                   "e * [1; 0] == e(1), e == single(1), single(1) < e, single([1 1]) < e])")),
            "logical 1x9 1 1 1 1 0 0 1 0 1");
}

// The limit for the number of elements comes first; an array below it that does not fit in the memory of the device
// gives another error, and the device can be used after both.
TEST(Interp, GpuArrayTooLarge) {
  struct Restore {
    double limit = Eigenkleid::maxElements();
    ~Restore() { Eigenkleid::setMaxElements(limit); }
  } restore;
  Classes c;
  c("x = gpuArray(ones(1, 3e5, 'single'));");
  for (const char* code : {"x + x.';", "x.' * x;"}) {
    Eigenkleid::setMaxElements(restore.limit);
    EXPECT_EQ(c(code), "error Eigenkleid:array:SizeLimitExceeded") << code;
    if (!Eigenkleid::gpu::backend()) continue;
    Eigenkleid::setMaxElements(1e12);  // the 360 GB of the result are more than a device has
    EXPECT_EQ(c(code), "error Eigenkleid:gpuArray:oom") << code;
  }
  EXPECT_EQ(c("gather(sum(x))"), "single 1x1 300000");
}

// Products of a sparse and a dense matrix, and the tests in the loop of a series, keep the values on the device.
TEST(Interp, GpuArraySparse) {
  using G = Eigenkleid::internal::GpuArrayObject<Eigenkleid::DefaultConfig>;
  const Eigenkleid::gpu::Backend* b = Eigenkleid::gpu::backend();
  const bool device = b && b->supportsDouble();
  Quiet q;
  q.in.eval("s = gpuArray(sparse([1 0 2; 0 0 3])); c = 1i * s; x = gpuArray([1; 2; 3]); y = [1 2; 3 4];");
  for (const char* code :
       {"s * x", "c * x", "s * (1i * x)", "s' * y", "c' * y", "y * s", "y * c", "sparse([1 2 3]) * x"}) {
    const G* r = G::of(q.in.eval(code));
    ASSERT_TRUE(r) << code;
    EXPECT_EQ(r->onDevice(), device) << code;
    EXPECT_FALSE(r->sparse) << code;
  }
  EXPECT_EQ(interp::repr(q.in.eval("gather([(s * x)' (c' * y(:, 1)).'])")), "doublec 1x5 7,0 9,0 0,-1 0,0 0,-11");
  EXPECT_EQ(interp::repr(q.in.eval("[issparse(s * x) issparse(s') issparse(s * s') isnumeric(s) islogical(s > 1)]")),
            "logical 1x5 0 1 1 1 1");
  EXPECT_EQ(interp::repr(q.in.eval("t = s; t(2, 1) = 5; gather([(t * x)' (s * x)'])")), "double 1x4 7 14 7 9");
  EXPECT_EQ(interp::repr(q.in.eval("u = s'; u(1, 2) = 5; gather([(u * [1; 1])' (s' * [1; 1])'])")),
            "double 1x6 6 0 5 1 0 5");
  EXPECT_THROW(q.in.eval("s * y"), Eigenkleid::Error);
  EXPECT_EQ(interp::repr(q.in.eval(
                "n = s; n(1, 2) = NaN; gather([allfinite(c) allfinite(n) isnan(norm(n, 1)) isnan(norm(n, inf)) "
                "norm(c, 1) == 5 norm(c, inf) == 3])")),
            "logical 1x6 1 0 1 1 1 1");
}

// Sparse results stay on the device, without their zeros, until the CPU needs them.
TEST(Interp, GpuArraySparseResults) {
  using G = Eigenkleid::internal::GpuArrayObject<Eigenkleid::DefaultConfig>;
  const Eigenkleid::gpu::Backend* b = Eigenkleid::gpu::backend();
  const bool device = b && b->supportsDouble();
  Quiet q;
  q.in.eval(
      "F = [0 1 0.2; -1.7 0 0; 0 0 0; 1 1 3]; H = sparse(F); K = sparse([1 0; -1 0.5; 0 0]); s = gpuArray(H); "
      "k = gpuArray(K); f = @(x) isequal(size(x), size(gather(x))) && issparse(gather(x)) && issparse(x);");
  for (const std::string code : {"s * k", "s * K", "s * (1i * k)", "1e-3 * round(s)", "round(s) / 4", "real(1i * s)",
                                 "abs(-s)", "(s * k) * k'", "round(0.4 * (s * k))"}) {
    const Array r = q.in.eval(code);
    ASSERT_TRUE(G::of(r)) << code;
    EXPECT_TRUE(G::of(r)->sparse) << code;
    EXPECT_EQ(G::of(r)->onDevice(), device) << code;
    EXPECT_EQ(interp::repr(q.in.eval("x = " + code + "; r = gather(x); f(x) && isequal(nnz(x), nnz(r), nnz(full(r)))")),
              "logical 1x1 1")
        << code;
  }
  EXPECT_EQ(interp::repr(q.in.eval("isequal(gather(s * k), H * K) && isequal(gather(round(s) / 4), round(H) / 4)")),
            "logical 1x1 1");
  EXPECT_EQ(interp::repr(q.in.eval("y = s * k; y(1, 1) = 7; isequal(gather(y), full(H * K) + [8 0; 0 0; 0 0; 0 0])")),
            "logical 1x1 1");
  EXPECT_THROW(q.in.eval("s * s"), Eigenkleid::Error);
}

// A copy to the CPU is made only when an operation needs it, and is kept.
TEST(Interp, GpuArrayPlace) {
  const Eigenkleid::gpu::Backend* b = Eigenkleid::gpu::backend();
  const bool device = b && b->supportsDouble();
  Quiet q;
  q.in.eval("H = sparse([0 1 0.2; -1.7 0 0; 0 0 4]); s = gpuArray(H); d = gpuArray([1 2; 3 4]); r = 2 * s;");
  const auto place = [&](const std::string& x) { return q.in.eval("el_gpuplace(" + x + ")").text(); };
  EXPECT_EQ(place("s"), device ? "both" : "cpu");
  EXPECT_EQ(place("d"), device ? "both" : "cpu");
  EXPECT_EQ(place("H"), "cpu");
  for (const char* code : {"r'", "r + s", "r - H", "full(r)", "r * r", "round(r)", "r * [1; 2; 3]"}) {
    q.in.eval(std::string("y = ") + code + ";");
    EXPECT_EQ(place("y"), device ? "device" : "cpu") << code;
  }
  q.in.eval("n = [nnz(r) norm(r, 1) norm(r, inf) allfinite(r)]; m = sum(r); k = sum(r, 2);");
  EXPECT_EQ(place("r"), device ? "device" : "cpu");
  EXPECT_EQ(
      interp::repr(q.in.eval("isequal(gather(n), [4 8.4 8 1]) && issparse(m) && isequal(gather(m), sum(2 * H)) && "
                             "isequal(gather(k), sum(2 * H, 2))")),
      "logical 1x1 1");
  q.in.eval("[i, j] = find(r);");
  EXPECT_EQ(place("r"), device ? "both" : "cpu");
  EXPECT_EQ(
      interp::repr(q.in.eval(
          "x = r; x(1, 2) = NaN; x = 1 * x; gather([isnan(norm(x, 1)) isnan(norm(x, inf)) allfinite(x) nnz(r - r)])")),
      "double 1x4 1 1 0 0");
}

// Smaller arrays can get the used memory of larger ones; the old values must not show.
TEST(Interp, GpuArrayReusedMemory) {
  Quiet q;
  q.in.eval(
      "ok = true;\n"
      "for n = 60:-3:6\n"
      "  A = single(reshape(mod(1:n * n, 7), n, n)); a = gpuArray(A);\n"
      "  S = sparse(double(A > 4)) * (n + 1i); s = gpuArray(S);\n"
      "  ok = ok && isequal(gather(a * a + a), A * A + A) && isequal(gather(sum(a)), sum(A));\n"
      "  ok = ok && isequal(gather(s * s), S * S) && isequal(gather(s + s'), S + S') && isequal(gather(full(s)), "
      "full(S));\n"
      "  clear a s\n"
      "end");
  EXPECT_EQ(interp::repr(q.in.eval("ok")), "logical 1x1 1");
}

TEST(Interp, GpuArraySolve) {
  const Eigenkleid::gpu::Backend* b = Eigenkleid::gpu::backend();
  const bool device = b && b->has("solve", {Eigenkleid::gpu::Type::Double});
  Quiet q;
  q.in.eval("A = magic(9) + 1i * eye(9); b = (1:9)'; x = gpuArray(A) \\ b; y = b' / gpuArray(A);");
  for (const char* x : {"x", "y"})
    EXPECT_EQ(q.in.eval("el_gpuplace(" + std::string(x) + ")").text(), device ? "device" : "cpu") << x;
  EXPECT_EQ(interp::repr(q.in.eval("norm(A * gather(x) - b) < 1e-12 && norm(gather(y) * A - b') < 1e-12")),
            "logical 1x1 1");
  // The warnings are those of the CPU.
  for (const char* code : {"gpuArray([1 2; 2 4]) \\ [1; 2]", "[1 2] / gpuArray(single([1 2; 2 4]))"}) {
    q.in.eval(std::string("lastwarn('', ''); x = ") + code + "; [~, id] = lastwarn();");
    EXPECT_EQ(q.in.eval("id").text(), "Eigenkleid:singularMatrix") << code;
    EXPECT_EQ(interp::repr(q.in.eval("any(isfinite(gather(x)))")), "logical 1x1 0") << code;
  }
  q.in.eval("lastwarn('', ''); x = gpuArray([1 2; 2 4 + 1e-15]) \\ [1; 2]; [~, id] = lastwarn();");
  EXPECT_EQ(q.in.eval("id").text(), "Eigenkleid:nearlySingularMatrix");
  q.in.eval("lastwarn('', ''); x = gpuArray([1 2; 3 4]) \\ [1; 2]; [~, id] = lastwarn();");
  EXPECT_EQ(q.in.eval("id").text(), "");
}

TEST(Interp, GpuArrayOnWorkers) {
  Quiet q;
  q.in.eval(
      "p = parpool(4); s = zeros(1, 16); parfor k = 1:16, g = gpuArray(k * ones(60)); h = g * g + single(1); "
      "s(k) = gather(sum(h(:)) + real(sum(sum(fft(g))))); end; delete(p);");
  EXPECT_EQ(interp::repr(q.in.eval("k = 1:16; isequal(s, 60^3 * k.^2 + 60^2 + 60^2 * k)")), "logical 1x1 1");
}

TEST(Interp, GpuArray) {
  Classes c;
  c("g = gpuArray(single([1 2; 3 4])); d = gpuArray([1 2; 3 4]); s = gpuArray.speye(3);");
  EXPECT_EQ(c("strjoin({class(g), underlyingType(g), classUnderlying(d), class(gather(g)), underlyingType(g * d)}) == "
              "\"gpuArray single double single single\""),
            "logical 1x1 1");
  EXPECT_EQ(c("[isa(g, 'gpuArray') isa(g, 'float') isa(g, 'single') isobject(g) isreal(g) issparse(s) isfloat(g)]"),
            "logical 1x7 1 1 0 1 1 1 1");
  EXPECT_EQ(c("[size(g) numel(g) ndims(g) length(g) size(g(:)) size(g(:, end))]"), "double 1x9 2 2 4 2 2 4 1 2 1");
  EXPECT_EQ(c("h = g; h(2, 2) = 10; h(:, 1) = []; gather([h.' g(1, :)])"), "single 1x4 2 10 1 2");
  EXPECT_EQ(c("a = 1:3; a(2) = gpuArray(5); class(a) == \"gpuArray\""), "logical 1x1 1");
  EXPECT_EQ(c("h = g; try, h(1, :) = [1 2 3]; catch, end, gather(h(:))'"), "single 1x4 1 3 2 4");
  EXPECT_EQ(c("n = 0; for k = g, n = n + k(1) * k(2); end, if n > 10, n = -n; end, gather(n)"), "single 1x1 -11");
  EXPECT_EQ(c("switch gpuArray(3), case 3, r = 1; otherwise, r = 0; end, r"), "double 1x1 1");
  EXPECT_EQ(c("[m, i] = max(g, [], 2); gather([m i])"), "single 2x2 2 4 2 2");
  EXPECT_EQ(c("q = {g, 1}; w.a = g; class(q{1}) == \"gpuArray\" && isa(w.a, 'gpuArray')"), "logical 1x1 1");
  EXPECT_EQ(c("isa(zeros(2, 'gpuArray'), 'gpuArray') && isa(ones(2, 'like', g), 'gpuArray') && isequal(g, gather(g))"),
            "logical 1x1 1");
  EXPECT_EQ(c("gather(pagefun(@mtimes, gpuArray(ones(1, 2, 2)), [1; 2]))"), "double 1x1x2 3 3");
  EXPECT_EQ(c("gather(arrayfun(@(x) x + 1, g))"), "single 2x2 2 4 3 5");
  EXPECT_EQ(c("x = gpuArray(int8([100 100])) + 100; gather(x)"), "int8 1x2 127 127");
  EXPECT_EQ(c("gpuDeviceCount == canUseGPU && existsOnGPU(g) == canUseGPU"), "logical 1x1 1");
  EXPECT_EQ(c("gpuArray({1})"), "error Eigenkleid:gpuArray:badClass");
  EXPECT_EQ(c("g(3, 3)"), "error Eigenkleid:badsubscript");
}

TEST(Interp, GpuArraySignedZero) {
  Classes c;
  c("x = single([-0 0 -0.4 0.7]); z = complex(x, -x); "
    "f = {@uminus, @abs, @sign, @fix, @round, @ceil, @floor, @sin, @tan, @asin, @atan, @sinh, @tanh, @asinh, @atanh, "
    "@angle, @(v) v * -1, @(v) v + v, "
    "@(v) imag(v + z), @(v) imag(v - z), @(v) imag(z + v), @(v) real(-z) + 0 * v, @(v) sum(v([1 1])), "
    "@(v) max(v, 0), @(v) min(0, v), @(v) atan2(v, -1), @(v) sqrt(v(1:2))};");
  EXPECT_EQ(c("bad = ''; for k = 1:numel(f), a = f{k}(x); b = gather(f{k}(gpuArray(x))); "
              "if any(sign(1 ./ a) ~= sign(1 ./ b)), bad = [bad func2str(f{k}) ' ']; end, end, bad"),
            "char 0x0")
      << c("sprintf('%s', bad)");
}

TEST(Interp, InputParserOnWorkers) {
  Quiet q;
  q.in.eval(
      "p = inputParser; p.addParameter('k', 0, @(x) x < 9);"
      "f = parfeval(@(p) p.Parameters, 1, p); c = fetchOutputs(f);"
      "parfor k = 1:4, z = inputParser; z.addParameter('k', 0); z.parse('k', k); w(k) = z.Results.k; end\n"
      "ok = isequal(c, {'k'}) && isequal(w, 1:4); delete(gcp('nocreate'));");
  EXPECT_EQ(q.in.var("ok").scalarDouble(), 1);
}

// Each change of the preferences reads and writes the whole file.
TEST(Interp, PreferencesOnWorkers) {
  Classes c;
  c("before = getenv('EIGENKLEID_PREFDIR'); d = tempname(); setenv('EIGENKLEID_PREFDIR', d); p = parpool(4)");
  c("parfor k = 1:80, n = sprintf('v%d', k); if mod(k, 4) == 0, getpref('g', n, k); elseif mod(k, 4) == 1, "
    "addpref('g', n, k); else, setpref('g', n, k); end, if mod(k, 8) == 0, rmpref('g', n); end, end");
  EXPECT_EQ(c("numel(fieldnames(getpref('g')))"), "double 1x1 70");
  EXPECT_EQ(c("isequal(sort(cell2mat(struct2cell(getpref('g')))'), setdiff(1:80, 8:8:80))"), "logical 1x1 1");
  EXPECT_EQ(c("isequal({dir(d).name}, {'.', '..', 'preferences.mat'})"), "logical 1x1 1");
  // A cancel ends the wait for the lock of another thread or program.
  {
    const Eigenkleid::internal::FolderLock lock(c.q.in.eval("d").text());
    EXPECT_EQ(c("F = parfeval(@() setpref('g', 'late', 1), 0); y = wait(F, 'finished', 0.2)"), "logical 1x1 0");
    EXPECT_EQ(c("cancel(F); y = wait(F, 'finished', 5)"), "logical 1x1 1");
  }
  EXPECT_EQ(c("setpref('g', 'last', 1); [ispref('g', 'late') ispref('g', 'last')]"), "logical 1x2 0 1");
  c("delete(p); rmdir(d, 's'); setenv('EIGENKLEID_PREFDIR', before)");
}

// The callbacks of a data queue run between the statements of the client and do not change the value of eval.
TEST(Interp, ValueOfEvalWithDataQueue) {
  Quiet q;
  q.in.eval(
      "p = parpool(1); n = 0; D = parallel.pool.DataQueue; afterEach(D, @count);\n"
      "function count(v), z = -1; assignin('base', 'n', evalin('base', 'n') + v); end");
  for (int k = 0; k < 20; ++k)
    EXPECT_EQ(interp::repr(q.in.eval("F = parfeval(@() send(D, 1), 0); pause(0.002); x = 42;")), "double 1x1 42");
  EXPECT_EQ(interp::repr(q.in.eval("wait(F); pause(0.01); n")), "double 1x1 20");
  EXPECT_EQ(q.err, "");
  q.in.eval("delete(p);");
}

// A loop without statements on a worker ends when its task is cancelled, and when the pool closes.
TEST(Interp, EmptyLoopOnWorker) {
  Quiet q;
  q.in.eval(
      "function forever(), while true, end, end\n"
      "p = parpool(1); f = parfeval(@forever, 0); wait(f, 'running'); cancel(f); ok = wait(f, 'finished', 30);\n"
      "parfeval(@forever, 0); g = parfeval(@forever, 0); delete(p);");
  EXPECT_EQ(q.in.var("ok").scalarDouble(), 1);
}

TEST(Interp, LoopLimitOnWorkers) {
  Quiet q;
  q.in.setMaxLoopIterations(100);
  q.in.eval(
      "function forever(), while true, x = 1; end, end\n"
      "parpool(1); f = parfeval(@forever, 0); ok = wait(f, 'finished', 30) && ~isempty(f.Error);");
  EXPECT_EQ(q.in.var("ok").scalarDouble(), 1);
}

}  // namespace

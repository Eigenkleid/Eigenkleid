// Eigenkleid: timers, whose functions run between the statements of a program.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_LibraryTimer_H
#define Eigenkleid_LibraryTimer_H

#include "Library.h"
#include <condition_variable>
#include <thread>

namespace Eigenkleid {
namespace internal {

// GNU Octave has no timers. The properties are those that the Spatial Math toolbox, Pulseq, MTEX and EEGLAB use; the
// argument of the functions, the count of tasks and Running agree with RunMat 0.7.6.
static constexpr const char timerClass[] = R"EL(
classdef timer < handle
  properties
    AveragePeriod = NaN; BusyMode = 'drop'; ErrorFcn = ''; ExecutionMode = 'singleShot'; InstantPeriod = NaN; Name = ''; ObjectVisibility = 'on'; Period = 1;
    StartDelay = 0; StartFcn = ''; StopFcn = ''; Tag = ''; TasksToExecute = Inf; TimerFcn = ''; UserData = [];
  end
  properties (SetAccess = private), Running = 'off'; TasksExecuted = 0; Type = 'timer'; end
  properties (Access = private), Due = Inf; First = 0; Last = 0; end
  methods
    function t = timer(varargin), t.Name = sprintf('timer-%d', el_timeradd(t)); if nargin > 0, set(t, varargin{:}); end, end
    function set.ExecutionMode(t, v), t.ExecutionMode = timer.choice('ExecutionMode', v, {'singleShot', 'fixedRate', 'fixedDelay', 'fixedSpacing'}); end
    function set.BusyMode(t, v), t.BusyMode = timer.choice('BusyMode', v, {'drop', 'queue', 'error'}); end
    function set.ObjectVisibility(t, v), t.ObjectVisibility = timer.choice('ObjectVisibility', v, {'on', 'off'}); end
    function set.Period(t, v), el_check(isnumeric(v) && isscalar(v) && isfinite(v) && v >= 0.001, 'timer', 'Period must be at least 0.001'); t.Period = double(v); end
    function set.StartDelay(t, v), el_check(isnumeric(v) && isscalar(v) && isfinite(v) && v >= 0, 'timer', 'StartDelay must not be negative'); t.StartDelay = double(v); end
    function set.TasksToExecute(t, v), el_check(isnumeric(v) && isscalar(v) && v >= 1 && v == fix(v), 'timer', 'TasksToExecute must be a positive integer or Inf'); t.TasksToExecute = double(v); end
    function set.TimerFcn(t, v), t.TimerFcn = timer.callback('TimerFcn', v); end
    function set.StartFcn(t, v), t.StartFcn = timer.callback('StartFcn', v); end
    function set.StopFcn(t, v), t.StopFcn = timer.callback('StopFcn', v); end
    function set.ErrorFcn(t, v), t.ErrorFcn = timer.callback('ErrorFcn', v); end
    function set(t, varargin)
      a = varargin; if isscalar(a) && isstruct(a{1}), a = reshape([fieldnames(a{1}) struct2cell(a{1})]', 1, []); end, el_check(mod(numel(a), 2) == 0, 'timer', 'properties must be given as name and value pairs');
      for j = 1:numel(t), for k = 1:2:numel(a), t(j).(timer.property(a{k})) = a{k+1}; end, end
    end
    function v = get(t, name)
      if nargin > 1, el_check(isscalar(t), 'timer', 'one timer is needed'); v = t.(timer.property(name)); return; end
      n = properties(t); v = struct(); for k = 1:numel(n), v.(n{k}) = t.(n{k}); end
    end
    function start(t)
      for k = 1:numel(t)
        x = t(k); if strcmp(x.Running, 'on'), error('Eigenkleid:timer:alreadyRunning', 'start: the timer ''%s'' runs already', x.Name); end
        x.TasksExecuted = 0; x.AveragePeriod = NaN; x.InstantPeriod = NaN; x.Running = 'on'; if call(x, 'StartFcn') && isvalid(x) && strcmp(x.Running, 'on'), arm(x, el_timernow() + x.StartDelay); end
      end
    end
    function stop(t), for k = 1:numel(t), x = t(k); if isvalid(x) && strcmp(x.Running, 'on'), arm(x, Inf); x.Running = 'off'; call(x, 'StopFcn'); end, end, end
    function wait(t), el_waittimer(t); end
    function delete(t), el_timerdrop(t); end
  end
  methods (Hidden)
    % One execution, when its time has come.
    function el_tick(t)
      if ~strcmp(t.Running, 'on'), return; end, now = el_timernow(); n = t.TasksExecuted + 1; t.TasksExecuted = n;
      if n == 1, t.First = now; else, t.InstantPeriod = now - t.Last; t.AveragePeriod = (now - t.First) / (n - 1); end, t.Last = now; due = t.Due; mode = t.ExecutionMode;
      if ~call(t, 'TimerFcn'), return; end, if ~isvalid(t) || ~strcmp(t.Running, 'on'), return; end, if strcmp(mode, 'singleShot') || n >= t.TasksToExecute, stop(t); return; end
      after = el_timernow();
      switch mode
        case 'fixedDelay', due = now + t.Period;
        case 'fixedSpacing', due = after + t.Period;
        otherwise
          due = due + t.Period;
          if due < after && strcmp(t.BusyMode, 'drop'), due = due + t.Period * ceil((after - due) / t.Period); elseif due < after && strcmp(t.BusyMode, 'error'), fail(t, 'a task was due before the last one ended'); return; end
      end, arm(t, due);
    end
  end
  methods (Access = private)
    function arm(t, due), t.Due = due; el_timerarm(t, due); end
    % Calls a function with the timer and a structure, or evaluates a text; false after an error, which stops the timer.
    function ok = call(t, name)
      ok = true; f = t.(name); if isempty(f), return; end, e = struct('Type', name, 'Data', struct('time', clock()));
      try, el_timercall(f, t, e); catch x, ok = false; fprintf(2, 'Error in %s of the timer ''%s'': %s\n', name, t.Name, x.message); if ~any(strcmp(name, {'ErrorFcn', 'StopFcn'})), fail(t, ''); end, end
    end
    function fail(t, why), if ~isempty(why), fprintf(2, 'Error in the timer ''%s'': %s\n', t.Name, why); end, if isvalid(t), call(t, 'ErrorFcn'); end, if isvalid(t), stop(t); end, end
  end
  methods (Static, Hidden)
    function v = choice(name, v, all), el_check(ischar(v) || isstring(v) && isscalar(v), 'timer', [name ' must be text']); k = find(strcmpi(char(v), all)); el_check(~isempty(k), 'timer', [name ' must be ' strjoin(all, ', ')]); v = all{k}; end
    function v = callback(name, v), if isstring(v) && isscalar(v), v = char(v); end, el_check(isempty(v) || ischar(v) || isa(v, 'function_handle') || iscell(v) && isa(v{1}, 'function_handle'), 'timer', [name ' must be a function handle, text or a cell array']); end
    function n = property(n), el_check(ischar(n) || isstring(n) && isscalar(n), 'timer', 'the name of a property must be text'); all = properties('timer'); k = find(strcmpi(char(n), all)); if isempty(k), error('Eigenkleid:timer:badProperty', 'timer: there is no property ''%s''', char(n)); end, n = all{k}; end
  end
end
)EL";
static constexpr const char timerFunctions[] = R"EL(
function t = timerfind(varargin), t = el_timerfind(varargin, false); end
function t = timerfindall(varargin), t = el_timerfind(varargin, true); end
function r = el_timerfind(a, hidden)
  el_check(mod(numel(a), 2) == 0, 'timerfind', 'properties must be given as name and value pairs'); r = []; c = el_timerlist();
  for k = 1:numel(c), t = c{k}; ok = hidden || strcmp(t.ObjectVisibility, 'on'); for j = 1:2:numel(a), ok = ok && isequal(get(t, a{j}), a{j+1}); end, if ok, if isempty(r), r = t; else, r(end+1) = t; end, end, end
end
)EL";

// Sets the signal of an interpreter at a time, from a thread of its own.
class Alarm {
 public:
  using Clock = std::chrono::steady_clock;
  explicit Alarm(std::shared_ptr<EventSignal> s) : m_signal(std::move(s)), m_thread([this] { run(); }) {}
  ~Alarm() {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_end = true;
    }
    m_changed.notify_all();
    m_thread.join();
  }
  void set(Clock::time_point due) {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_due = due;
    }
    m_changed.notify_all();
  }

 private:
  std::shared_ptr<EventSignal> m_signal;
  std::mutex m_mutex;
  std::condition_variable m_changed;
  Clock::time_point m_due = Clock::time_point::max();
  bool m_end = false;
  std::thread m_thread;  // the last member, because it uses the others

  void run() {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_end) {
      if (m_due == Clock::time_point::max()) {
        m_changed.wait(lock);
      } else if (Clock::now() < m_due) {
        m_changed.wait_until(lock, Clock::time_point(m_due));
      } else {
        m_due = Clock::time_point::max();
        lock.unlock();
        m_signal->raise(EventSignal::timer);
        lock.lock();
      }
    }
  }
};

// The timers of an interpreter that were not deleted.
template <typename Config>
struct Timers {
  using In = Interpreter<Config>;
  using Clock = Alarm::Clock;
  struct Entry {
    Array object;
    double due = std::numeric_limits<double>::infinity();
  };
  std::vector<Entry> all;
  int made = 0;
  bool running = false;  // a function of a timer runs; the others wait for its end
  std::unique_ptr<Alarm> alarm;
  const Clock::time_point begin = Clock::now();

  double now() const { return std::chrono::duration<double>(Clock::now() - begin).count(); }
  double next() const {
    double due = std::numeric_limits<double>::infinity();
    for (const Entry& e : all) due = std::min(due, e.due);
    return due;
  }
  auto find(const ObjectPtr& p) {
    return std::find_if(all.begin(), all.end(), [&](const Entry& e) { return e.object.object() == p; });
  }
  void setAlarm(In& in) {
    if constexpr (Config::parallel) {
      const double due = next();
      if (!alarm && std::isinf(due)) return;
      if (!alarm) alarm = std::make_unique<Alarm>(in.sharedSignal());
      alarm->set(due < 1e9 ? begin + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(due))
                           : Clock::time_point::max());
    }
  }
  // Runs the timers whose time has come, each at most once, so that they cannot hold the program here.
  void run(In& in) {
    if (running) return;
    struct Running {
      bool& b;
      ~Running() { b = false; }
    } reset{running = true};
    for (size_t n = all.size(); n > 0; --n) {
      auto e = std::min_element(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.due < b.due; });
      if (e == all.end() || e->due > now()) break;
      e->due = std::numeric_limits<double>::infinity();
      const Array t = e->object;
      in.runCallback([&] { in.callLibrary("el_tick", {t}, 0); },
                     [&](const std::string& m) { in.printError("Error in a timer: " + m + "\n"); });
    }
    setAlarm(in);
  }
};

template <typename Config>
void Lib<Config>::registerTimer(In& in) {
  auto s = std::make_shared<Timers<Config>>();
  auto def = [&](const char* name, typename In::Builtin f) { in.addFunction(name, std::move(f), true); };
  in.setTimerEvents([s](In& in) { s->run(in); }, [s] { return std::max(s->next() - s->now(), 0.0); });
  def("el_timernow", [s](In&, Values& a, int) {
    nargs(a, 0, 0);
    return one(number(s->now()));
  });
  def("el_timeradd", [s](In&, Values& a, int) {
    nargs(a, 1, 1);
    s->all.push_back({a[0]});
    return one(number(double(++s->made)));
  });
  def("el_timerdrop", [s](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    for (const ObjectPtr& p : a[0].template data<ObjectPtr>()) {
      const auto e = s->find(p);
      if (e != s->all.end()) s->all.erase(e);
    }
    s->setAlarm(in);
    return {};
  });
  def("el_timerarm", [s](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    const auto e = s->find(a[0].object());
    if (e != s->all.end()) e->due = num(a[1]);
    s->setAlarm(in);
    return {};
  });
  def("el_timerlist", [s](In&, Values& a, int) {
    nargs(a, 0, 0);
    std::vector<Array> v;
    for (const auto& e : s->all) v.push_back(e.object);
    return one(Array::cellRow(std::move(v)));
  });
  // el_timercall(f, timer, event)
  def("el_timercall", [](In& in, Values& a, int) -> Values {
    nargs(a, 3, 3);
    const Array f = a[0];
    if (isText(f)) {
      in.inWorkspace(true, [&] { return in.evalString(f.text(), 0); });
    } else if (f.is(ClassId::Cell)) {
      const auto& c = f.template data<Array>();
      Values v{a[1], a[2]};
      v.insert(v.end(), c.begin() + 1, c.end());
      in.callValue(c[0], std::move(v), 0);
    } else {
      in.callValue(f, {a[1], a[2]}, 0);
    }
    return {};
  });
  // Waits until none of the timers runs.
  def("el_waittimer", [s](In& in, Values& a, int) -> Values {
    nargs(a, 1, 1);
    const auto running = [&](const ObjectPtr& p) {
      if (s->find(p) == s->all.end()) return false;
      return in.callLibrary("get", {Array::object(p), Array::chars("Running")}, 1).at(0).text() == "on";
    };
    const std::vector<ObjectPtr> t = a[0].template data<ObjectPtr>();
    if (s->running && std::any_of(t.begin(), t.end(), running))
      raise("wait: a function of a timer cannot wait for a timer", "Eigenkleid:timer:waitInCallback");
    in.waitUntil([&] { return std::none_of(t.begin(), t.end(), running); }, std::numeric_limits<double>::infinity());
    return {};
  });
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_LibraryTimer_H

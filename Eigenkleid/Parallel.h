// Eigenkleid: a pool of worker threads for parfeval, parfor and spmd; each worker has its own interpreter.
// SPDX-License-Identifier: MPL-2.0
#ifndef Eigenkleid_Parallel_H
#define Eigenkleid_Parallel_H

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#ifndef _WIN32
#include <pthread.h>
#endif

namespace Eigenkleid {
namespace internal {

using ArrayMap = std::function<Array(const Array&)>;

// Data that the workers of one spmd block exchange.
struct SpmdGroup {
  explicit SpmdGroup(int n) : size(n), slots(static_cast<size_t>(n)) {}
  const int size;
  std::mutex mutex;
  std::condition_variable changed;
  std::vector<Array> slots, result;
  int arrived = 0;
  size_t round = 0;
  bool failed = false;
  std::set<int> left;                                           // the workers that came to the end of the block
  std::shared_ptr<std::atomic<bool>> stop;                      // set to end the block
  std::map<std::tuple<int, int, int>, std::deque<Array>> mail;  // from, to, tag

  // Waits for data from one worker, or from all with from = -1.
  template <typename Pred>
  void waitFor(std::unique_lock<std::mutex>& lock, int from, Pred ready) {
    const auto gone = [&] { return from < 0 ? !left.empty() : left.count(from) > 0; };
    while (!changed.wait_for(lock, std::chrono::milliseconds(50), [&] { return failed || gone() || ready(); }))
      if (stop && stop->load()) raise("The task was cancelled", "Eigenkleid:parallel:cancelled");
    if (ready()) return;
    if (failed) raise("Another worker of the spmd block failed", "Eigenkleid:spmd:aborted");
    raise("Another worker came to the end of the spmd block without the data that this one waits for",
          "Eigenkleid:spmd:aborted");
  }
  // Every worker gives a value and gets the values of all workers.
  std::vector<Array> gather(int worker, const Array& v) {
    std::unique_lock<std::mutex> lock(mutex);
    slots[size_t(worker)] = v;
    const size_t now = round;
    if (++arrived == size) {
      result = slots;
      arrived = 0;
      ++round;
      changed.notify_all();
    } else {
      waitFor(lock, -1, [&] { return round != now; });
    }
    return result;
  }
  void leave(int worker, bool error) {
    std::lock_guard<std::mutex> lock(mutex);
    left.insert(worker);
    failed = failed || error;
    changed.notify_all();
  }
};

template <typename Config>
class WorkerPool;

// What an interpreter knows when it belongs to a worker.
template <typename Config>
struct WorkerContext {
  WorkerPool<Config>* pool = nullptr;
  int index = 0;
  std::shared_ptr<std::atomic<bool>> stop;  // set to end the running task
  std::shared_ptr<SpmdGroup> group;
  int groupIndex = 0;
  std::string output;
};

struct DataQueueState {
  std::mutex mutex;
  std::deque<Array> items;
  std::vector<Array> callbacks;  // used by the client only
};
struct ValueStoreState {
  std::mutex mutex;
  std::map<std::string, Array> values;
};
struct FutureState {
  enum State { Unavailable, Queued, Running, Finished };
  std::atomic<State> state{Unavailable};  // set last, after the results
  int id = 0, nargout = 0;
  std::vector<Array> outputs;
  bool failed = false, read = false;
  std::string message, identifier, diary, function;
  std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
};

// Objects that keep their identity when a worker gets them.
struct SharedHandle : HandleObject {
  Ptr ported(const ArrayMap&) const override { return std::const_pointer_cast<HandleObject>(shared_from_this()); }
};
struct DataQueueObject : SharedHandle {
  std::shared_ptr<DataQueueState> state = std::make_shared<DataQueueState>();
  bool pollable = false;
  std::string className() const override {
    return pollable ? "parallel.pool.PollableDataQueue" : "parallel.pool.DataQueue";
  }
  void unlink() override {
    std::vector<Array> calls;
    std::deque<Array> dropped, kept;
    std::lock_guard<std::mutex> lock(state->mutex);
    calls.swap(state->callbacks);
    dropped.swap(state->items);
    for (const Array& v : dropped)
      if (!refersToObjects(v)) kept.push_back(v);
    state->items.swap(kept);
  }
  std::vector<std::string> properties() const override { return {"QueueLength"}; }
  bool property(const std::string& name, Array& out) const override {
    if (name != "QueueLength") return false;
    std::lock_guard<std::mutex> lock(state->mutex);
    out = Array::scalar(double(state->items.size()));
    return true;
  }
};
// A value on its way to another interpreter that has objects in a cycle; the copies are freed with it.
struct PortedCycle : HandleObject {
  Array value;
  std::vector<ObjectPtr> nodes;
  ~PortedCycle() override {
    for (const ObjectPtr& p : nodes) p->unlink();
  }
  std::string className() const override { return value.className(); }
};
// Objects that give out values; owner is the interpreter that takes them.
template <typename Config>
struct BoundHandle : HandleObject {
  Interpreter<Config>* owner = nullptr;
  Array taken(const Array& a) const { return owner ? owner->importValue(a) : a; }
};
template <typename Config>
struct ValueStoreObject : BoundHandle<Config> {
  using Ptr = HandleObject::Ptr;
  std::shared_ptr<ValueStoreState> state = std::make_shared<ValueStoreState>();
  Ptr ported(const ArrayMap&) const override { return std::make_shared<ValueStoreObject>(*this); }
  bool keyed() const override { return true; }
  Array lookup(const Array& key) const override {
    const std::string k = key.text();
    std::unique_lock<std::mutex> lock(state->mutex);
    auto it = state->values.find(k);
    if (it == state->values.end())
      raise("There is no key '" + k + "' in the value store", "Eigenkleid:ValueStore:noKey");
    const Array v = it->second;
    lock.unlock();
    return this->taken(v);
  }
  Ptr withElement(const Array& key, const Array& v, const Ptr& self) const override {
    const Array sent = this->owner ? this->owner->exportValue(v) : v;
    std::lock_guard<std::mutex> lock(state->mutex);
    state->values[key.text()] = sent;
    return self;
  }
  std::string className() const override { return "ValueStore"; }
};
struct ClusterObject : SharedHandle {
  std::map<std::string, Array> values;
  std::string className() const override { return "parallel.Cluster"; }
  std::vector<std::string> properties() const override {
    std::vector<std::string> n;
    for (const auto& v : values) n.push_back(v.first);
    return n;
  }
  bool property(const std::string& name, Array& out) const override {
    auto it = values.find(name);
    if (it == values.end()) return false;
    out = it->second;
    return true;
  }
  Ptr withProperty(const std::string& name, const Array& v) const override {
    auto self = std::const_pointer_cast<HandleObject>(shared_from_this());
    static_cast<ClusterObject&>(*self).values[name] = v;
    return self;
  }
};

// Paths and definitions of the client that the workers need.
template <typename Config>
struct WorkerSetup {
  size_t version = 0;
  size_t pathVersion = 0, classClears = 0, hostVersion = 0, maxIterations = 0;
  std::string folder;
  std::vector<std::string> path;
  std::vector<StartFolder> startPath;
  std::string installFolder;
  std::vector<std::shared_ptr<const syntax::Program>> definitions;
  std::vector<std::tuple<std::string, typename Interpreter<Config>::Builtin, bool>> functions;
  double hostLimit = 0;
};

// The data that the tasks of parfor or spmd share. The client empties it when all tasks ended: the thread of a worker
// can keep it a moment longer, and an array with one owner changes without a copy.
template <typename Shared>
struct SharedByTasks {
  const std::shared_ptr<Shared> data;
  template <typename... Args>
  explicit SharedByTasks(Args&&... args) : data(std::make_shared<Shared>(std::forward<Args>(args)...)) {}
  ~SharedByTasks() {
    if (data->left == 0) data->clear();
  }
  SharedByTasks(const SharedByTasks&) = delete;
  SharedByTasks& operator=(const SharedByTasks&) = delete;
};

template <typename Config>
class WorkerPool {
 public:
  using In = Interpreter<Config>;
  using Task = std::function<void(In&)>;
  using Setup = WorkerSetup<Config>;

  struct Slot;

  std::shared_ptr<ValueStoreState> store = std::make_shared<ValueStoreState>();
  std::shared_ptr<ClusterObject> cluster;
  ObjectPtr handle;  // the pool object that the client has
  Array idleTimeout = Array::scalar(30);
  int id = 0;
  bool threads = false;

  void setNetwork(net::BackendPtr b) {
    std::lock_guard<std::mutex> lock(mutex);
    m_network = std::move(b);
  }
  net::BackendPtr network() {
    std::lock_guard<std::mutex> lock(mutex);
    return m_network;
  }

  // How long the client waits for cleanup tasks of cancelled tasks before it stops them too, and how long for a worker
  // that does not answer, before the program goes on without it.
  static inline std::atomic<double> cleanupSeconds{10}, answerSeconds{60};

  // The workers share the pool with the client, which must close it.
  static std::shared_ptr<WorkerPool> start(int n) {
    std::shared_ptr<WorkerPool> p(new WorkerPool(n));
    try {
      for (int k = 0; k < n; ++k) p->startThread(p, k);
      std::unique_lock<std::mutex> lock(p->mutex);
      p->done.wait(lock, [&] { return p->m_ready == n; });
      if (!p->m_problem.empty()) raise("parpool: " + p->m_problem, "Eigenkleid:parpool:startFailed");
    } catch (...) {
      p->close();
      throw;
    }
    return p;
  }
  WorkerPool(const WorkerPool&) = delete;
  WorkerPool& operator=(const WorkerPool&) = delete;

  int size() const { return int(m_slots.size()); }
  bool open() const { return !m_closed; }
  // Cancels all tasks and waits for the workers. The result is the number of workers that did not answer: their threads
  // go on alone, and the memory of the pool stays.
  int close(EventSignal* client = nullptr) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (m_closed) return 0;
      m_closed = true;
      m_queue.clear();
      for (Slot& s : m_slots) {
        s.direct.clear();
        if (s.running) interrupt(s);
      }
      m_wake.notify_all();
    }
    const auto over = [](const Slot& s) { return s.ended || !s.started; };
    const bool all = waitForCancelled([&] { return std::all_of(m_slots.begin(), m_slots.end(), over); },
                                      [](const Slot& s) { return s.running != nullptr; }, client,
                                      [&](double seconds) {
                                        return seconds > cleanupSeconds + answerSeconds ||
                                               std::all_of(m_slots.begin(), m_slots.end(),
                                                           [&](Slot& s) { return over(s) || overdue(s); });
                                      });
    int lost = 0;
    for (Slot& s : m_slots) {
      if (!s.started) continue;
      std::unique_lock<std::mutex> lock(mutex);
      const bool ended = all || s.ended;
      if (!ended) s.lost = true, ++lostWorkers;
      lock.unlock();
      if (ended)
        join(s.thread);
      else
        detach(s.thread), ++lost;
      s.started = false;
    }
    workersOfAll() -= size() - lost;
    {
      // The values of the store can have the store itself.
      std::map<std::string, Array> values;
      std::lock_guard<std::mutex> lock(store->mutex);
      values.swap(store->values);
      for (const auto& v : values)
        if (!refersToObjects(v.second)) store->values.insert(v);
    }
    handle = nullptr;
    done.notify_all();
    return lost;
  }
  // The number of threads of all pools that did not end yet, although their pool is closed.
  static inline std::atomic<int> lostWorkers{0};

  // Ends the tasks that have this flag. A task that runs ends as after an interrupt: try does not catch it, and its
  // onCleanup tasks run to their end.
  void cancel(const std::shared_ptr<std::atomic<bool>>& stop) {
    std::lock_guard<std::mutex> lock(mutex);
    stop->store(true);
    for (Slot& s : m_slots)
      if (s.running == stop) interrupt(s);
    done.notify_all();
  }
  // Takes the tasks with this flag that did not start out of the queues, under the lock, and gives their number.
  int withdraw(const std::shared_ptr<std::atomic<bool>>& stop) {
    int n = 0;
    const auto from = [&](std::deque<Job>& q) {
      const auto end = std::remove_if(q.begin(), q.end(), [&](const Job& j) { return j.stop == stop; });
      n += int(q.end() - end);
      q.erase(end, q.end());
    };
    from(m_queue);
    for (Slot& s : m_slots) from(s.direct);
    return n;
  }
  // Waits until ready() holds under the lock, after cancel(stop). The result is the name of a function of the host
  // program when only calls over the limit are left, else nullptr. Those tasks go on, so that they must own their data.
  using HostName = std::shared_ptr<const std::string>;
  template <typename Pred>
  HostName waitForCancelled(Pred ready, const std::shared_ptr<std::atomic<bool>>& stop, EventSignal* client) {
    HostName name;
    waitForCancelled(
        ready, [&](const Slot& s) { return s.running == stop; }, client,
        [&](double) { return bool(name = blocking(stop, true)); });
    return name;
  }
  // A function of the host program that is over the limit and holds up the tasks of stop, under the lock. With all, it
  // must hold up each of them that did not end.
  HostName blocking(const std::shared_ptr<std::atomic<bool>>& stop, bool all) {
    if (!(hostLimit < std::numeric_limits<double>::infinity())) return nullptr;
    HostName name;
    const auto has = [&](const std::deque<Job>& q) {
      return std::any_of(q.begin(), q.end(), [&](const Job& j) { return j.stop == stop; });
    };
    bool anyFree = false;
    for (Slot& s : m_slots) {
      const HostName h = overdue(s);
      anyFree = anyFree || !h;
      if (s.running != stop && !has(s.direct)) continue;
      if (h && !all) return h;
      if (!h && all) return nullptr;
      if (h) name = h;
    }
    if (has(m_queue)) {
      if (anyFree) return nullptr;
      name = overdue(m_slots[0]);
    }
    return name;
  }
  std::atomic<double> hostLimit{std::numeric_limits<double>::infinity()};
  // Notes that a worker runs a function of the host program. Only the outer one of nested calls counts.
  class HostCall {
   public:
    HostCall(WorkerPool& p, int worker, HostName name) : m_slot(p.m_slots[size_t(worker)]) {
      std::lock_guard<std::mutex> lock(m_slot.hostMutex);
      if (m_slot.host) return;
      m_slot.host = std::move(name);
      m_slot.hostSince = std::chrono::steady_clock::now();
      m_outer = true;
    }
    ~HostCall() {
      if (!m_outer) return;
      std::lock_guard<std::mutex> lock(m_slot.hostMutex);
      m_slot.host = nullptr;
    }
    HostCall(const HostCall&) = delete;
    HostCall& operator=(const HostCall&) = delete;

   private:
    typename WorkerPool::Slot& m_slot;
    bool m_outer = false;
  };

  // Adds a task for any worker, or for one worker (from 0). stop ends the task early.
  void submit(Task task, std::shared_ptr<std::atomic<bool>> stop, std::shared_ptr<const Setup> setup, int worker = -1) {
    std::lock_guard<std::mutex> lock(mutex);
    (worker < 0 ? m_queue : m_slots[size_t(worker)].direct)
        .push_back({std::move(task), std::move(stop), std::move(setup)});
    m_wake.notify_all();
  }
  // Waits on the client until ready() holds under the lock; callbacks and output of the workers are handled meanwhile.
  template <typename Pred>
  bool waitUntil(In& in, Pred ready, double seconds = std::numeric_limits<double>::infinity()) {
    const auto begin = std::chrono::steady_clock::now();
    struct Waiting {
      int& n;
      explicit Waiting(int& w) : n(w) { ++n; }
      ~Waiting() { --n; }
    } waiting(m_waiting);
    while (true) {
      in.signal().checkInterrupt();
      in.checkWorker();
      pump(in);
      std::unique_lock<std::mutex> lock(mutex);
      if (ready()) break;
      if (std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count() >= seconds) return false;
      done.wait_for(lock, std::chrono::milliseconds(20), [&] { return ready() || !m_events.empty(); });
    }
    pump(in);
    return true;
  }
  bool inUse() const { return m_waiting > 0; }
  size_t waiting() {
    std::lock_guard<std::mutex> lock(mutex);
    return std::accumulate(m_slots.begin(), m_slots.end(), m_queue.size(),
                           [](size_t n, const Slot& s) { return n + s.direct.size(); });
  }
  bool pending() const { return m_pending.load(std::memory_order_relaxed); }
  // Runs on the client: prints the output of the workers and calls the functions of data queues.
  void pump(In& in) {
    if (!pending()) return;
    std::deque<Event> events;
    {
      std::lock_guard<std::mutex> lock(mutex);
      events.swap(m_events);
      m_pending = false;
    }
    for (Event& e : events) {
      if (!e.queue)
        in.print(e.text);
      else
        in.deliver(e.queue, e.value);
    }
  }
  void sendText(const std::string& s) {
    if (s.empty()) return;
    std::lock_guard<std::mutex> lock(mutex);
    m_events.push_back({nullptr, Array(), s});
    m_pending = true;
    done.notify_all();
  }
  void sendValue(std::shared_ptr<DataQueueState> q, Array v) {
    std::lock_guard<std::mutex> lock(mutex);
    m_events.push_back({std::move(q), std::move(v), ""});
    m_pending = true;
    done.notify_all();
  }

  std::mutex mutex;
  std::condition_variable done;  // a task ended, or an event came

 private:
  struct Job {
    Task run;
    std::shared_ptr<std::atomic<bool>> stop;
    std::shared_ptr<const Setup> setup;
  };
  struct Event {
    std::shared_ptr<DataQueueState> queue;
    Array value;
    std::string text;
  };
  static std::atomic<int>& workersOfAll() {
    static std::atomic<int> n{0};
    return n;
  }
  std::condition_variable m_wake;
  std::deque<Job> m_queue;
  net::BackendPtr m_network;
  std::deque<Event> m_events;
  std::atomic<bool> m_pending{false};
  int m_waiting = 0;  // waits of the client that are in work
  std::atomic<bool> m_closed{false};
  int m_ready = 0;        // workers that started, or could not
  std::string m_problem;  // why one could not

  // Stops the task of a worker, under the lock.
  static void interrupt(Slot& s) {
    s.running->store(true);
    s.signal->requestInterrupt();
  }
  // Waits for the workers whose slots satisfy mine. After some time, or when the user asks a second time, their cleanup
  // tasks are stopped too. The result is false when giveUp(seconds) ended the wait.
  template <typename Pred, typename Mine, typename GiveUp>
  bool waitForCancelled(Pred ready, Mine mine, EventSignal* client, GiveUp giveUp) {
    // Meanwhile an interrupt of the client waits as for its own cleanup tasks, and interruptCleanups comes here.
    struct Holding {
      EventSignal* client;
      const bool before;
      explicit Holding(EventSignal* c) : client(c), before(c && c->holding.exchange(true)) {}
      ~Holding() {
        if (client) client->holding = before;
      }
    } holding(client);
    const auto begin = std::chrono::steady_clock::now();
    bool force = false;
    std::unique_lock<std::mutex> lock(mutex);
    while (!done.wait_for(lock, std::chrono::milliseconds(20), ready)) {
      const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
      force = force || seconds > cleanupSeconds || (client && client->take(EventSignal::cleanup));
      if (force)
        for (Slot& s : m_slots)
          if (s.signal && mine(s)) s.signal->interruptCleanups();
      if (giveUp(seconds)) return false;
    }
    return true;
  }
  // The function of the host program that a worker runs for longer than the limit.
  HostName overdue(Slot& s) {
    std::lock_guard<std::mutex> lock(s.hostMutex);
    if (!s.host) return nullptr;
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - s.hostSince).count();
    return seconds > hostLimit ? s.host : nullptr;
  }

  // Deep recursion in the interpreter needs more stack than threads usually get.
#ifndef _WIN32
  using Thread = pthread_t;
  using Start = std::pair<std::shared_ptr<WorkerPool>, int>;
  static void* entry(void* p) {
    const std::unique_ptr<Start> a(static_cast<Start*>(p));
    a->first->work(a->second);
    return nullptr;
  }
  void startThread(const std::shared_ptr<WorkerPool>& self, int k) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, size_t(64) << 20);
    auto arg = std::make_unique<Start>(self, k);
    Slot& s = m_slots[size_t(k)];
    int e = pthread_create(&s.thread, &attr, &WorkerPool::entry, arg.get());
    pthread_attr_destroy(&attr);
    if (e) raise("parpool: a worker thread could not be started", "Eigenkleid:parpool:startFailed");
    arg.release();
    s.started = true;
  }
  static void join(Thread& t) { pthread_join(t, nullptr); }
  static void detach(Thread& t) { pthread_detach(t); }
#else
  using Thread = std::thread;
  void startThread(const std::shared_ptr<WorkerPool>& self, int k) {
    m_slots[size_t(k)].thread = std::thread([self, k] { self->work(k); });
    m_slots[size_t(k)].started = true;
  }
  static void join(Thread& t) { t.join(); }
  static void detach(Thread& t) { t.detach(); }
#endif

 public:
  struct Slot {
    std::deque<Job> direct;
    std::shared_ptr<std::atomic<bool>> running;  // the flag of the task that runs
    EventSignal* signal = nullptr;               // of the interpreter of the worker, while it works
    bool ended = false;
    bool lost = false;     // the client did not wait for the end
    bool started = false;  // used by the client only
    Thread thread{};
    std::mutex hostMutex;  // for the next two
    std::shared_ptr<const std::string> host;
    std::chrono::steady_clock::time_point hostSince;
  };

 private:
  std::vector<Slot> m_slots;

  explicit WorkerPool(int n) : m_slots(static_cast<size_t>(n)) {
    if ((workersOfAll() += n) > Config::maxWorkers) {
      workersOfAll() -= n;
      raise("parpool: there can be only " + std::to_string(Config::maxWorkers) + " workers at the same time",
            "Eigenkleid:parpool:tooMany");
    }
  }

  void work(int k) {
    std::string problem;
    try {
      serve(k);
    } catch (const std::exception& e) {
      problem = e.what();
    } catch (...) {
      problem = "a worker could not start";
    }
    std::lock_guard<std::mutex> lock(mutex);
    if (!problem.empty()) ++m_ready, m_problem = problem;
    Slot& s = m_slots[size_t(k)];
    s.ended = true;
    if (s.lost) --lostWorkers, --workersOfAll();
    done.notify_all();
  }
  void serve(int k) {
    std::seed_seq seed{5489u, unsigned(k + 1)};
    MathHelpers<Config>::rng().seed(seed);
    WorkerContext<Config> context;
    context.pool = this;
    context.index = k + 1;
    In in;
    in.joinPool(&context);
    Slot& slot = m_slots[size_t(k)];
    struct Served {  // no one may use the signal of the interpreter after this
      WorkerPool& p;
      Slot& s;
      ~Served() {
        std::lock_guard<std::mutex> lock(p.mutex);
        s.signal = nullptr;
        s.running = nullptr;
      }
    } served{*this, slot};
    EventSignal& signal = in.signal();
    const UseSignal use(signal);
    {
      std::lock_guard<std::mutex> lock(mutex);
      slot.signal = &signal;
      ++m_ready;
      done.notify_all();
    }
    size_t version = 0;
    while (true) {
      Job job;
      {
        std::unique_lock<std::mutex> lock(mutex);
        m_wake.wait(lock, [&] { return m_closed || !slot.direct.empty() || !m_queue.empty(); });
        if (m_closed) return;
        auto& from = slot.direct.empty() ? m_queue : slot.direct;
        job = std::move(from.front());
        from.pop_front();
        // From here on a cancel comes as an interrupt.
        signal.take(EventSignal::interrupt | EventSignal::cleanup);
        signal.running = true;
        slot.running = job.stop;
        if (job.stop->load()) signal.requestInterrupt();
      }
      context.stop = job.stop;
      if (job.setup && job.setup->version != version) {
        try {
          in.applySetup(*job.setup);
          version = job.setup->version;
        } catch (const std::exception& e) {
          sendText(std::string("Warning: A worker could not take over the functions and classes of the program: ") +
                   e.what() + "\n");
        } catch (const Interrupted&) {
          signal.requestInterrupt();  // for the task
        } catch (...) {
          sendText("Warning: A worker could not take over the functions and classes of the program\n");
        }
      }
      try {
        job.run(in);
        job = Job();
        in.endTask();
      } catch (...) {
        // The tasks report their errors themselves, so that this is a last resort: the worker must not end the program.
        sendText("Warning: A worker had an error after a task\n");
      }
      std::lock_guard<std::mutex> lock(mutex);
      signal.running = false;
      slot.running = nullptr;
      done.notify_all();
    }
  }
};

template <typename Config>
struct PoolObject : BoundHandle<Config> {
  using Ptr = HandleObject::Ptr;
  Ptr ported(const ArrayMap&) const override { return std::make_shared<PoolObject>(*this); }
  std::weak_ptr<WorkerPool<Config>> pool;
  bool threads = false;
  std::string className() const override { return threads ? "parallel.ThreadPool" : "parallel.ProcessPool"; }
  bool isA(const std::string& n) const override { return n == className() || n == "parallel.Pool" || n == "handle"; }
  std::vector<std::string> properties() const override {
    return {"Connected", "NumWorkers", "ID", "Cluster", "ValueStore", "IdleTimeout", "SpmdEnabled"};
  }
  bool property(const std::string& name, Array& out) const override {
    auto p = pool.lock();
    const bool open = p && p->open();
    if (name == "Connected")
      out = Array::logical(open);
    else if (name == "Busy")
      out = Array::logical(false);
    else if (name == "SpmdEnabled")
      out = Array::logical(!threads);
    else if (name == "NumWorkers")
      out = Array::scalar(open ? p->size() : 0);
    else if (!open)
      return false;
    else if (name == "ID")
      out = Array::scalar(p->id);
    else if (name == "Cluster")
      out = Array::object(p->cluster);
    else if (name == "IdleTimeout")
      out = p->idleTimeout;
    else if (name == "ValueStore") {
      auto s = std::make_shared<ValueStoreObject<Config>>();
      s->owner = this->owner;
      s->state = p->store;
      out = Array::object(s);
    } else {
      return false;
    }
    return true;
  }
  Ptr withProperty(const std::string& name, const Array& v) const override {
    auto p = pool.lock();
    if (name != "IdleTimeout" || !p) return nullptr;
    p->idleTimeout = v;
    return std::const_pointer_cast<HandleObject>(this->shared_from_this());
  }
};

template <typename Config>
struct FutureObject : BoundHandle<Config> {
  using Ptr = HandleObject::Ptr;
  Ptr ported(const ArrayMap&) const override { return std::make_shared<FutureObject>(*this); }
  std::shared_ptr<FutureState> state = std::make_shared<FutureState>();
  std::weak_ptr<WorkerPool<Config>> pool;

  std::string className() const override { return "parallel.FevalFuture"; }
  bool isA(const std::string& n) const override { return n == className() || n == "parallel.Future" || n == "handle"; }
  Ptr prototype() const override { return std::make_shared<FutureObject>(); }
  std::vector<std::string> properties() const override {
    return {"ID", "Function", "State", "Error", "Read", "NumOutputArguments"};
  }
  bool property(const std::string& name, Array& out) const override {
    static const char* names[] = {"unavailable", "queued", "running", "finished"};
    auto p = pool.lock();
    std::unique_lock<std::mutex> lock;
    if (p) lock = std::unique_lock<std::mutex>(p->mutex);
    const FutureState& s = *state;
    if (name == "ID")
      out = Array::scalar(s.id);
    else if (name == "State")
      out = Array::chars(names[int(s.state)]);
    else if (name == "Function")
      out = Array::chars(s.function);
    else if (name == "Read")
      out = Array::logical(s.read);
    else if (name == "Diary")
      out = Array::chars(s.diary);
    else if (name == "NumOutputArguments")
      out = Array::scalar(s.nargout);
    else if (name == "OutputArguments") {
      std::vector<Array> v;
      for (const Array& a : s.outputs) v.push_back(this->taken(a));
      out = Array::cellRow(std::move(v));
    } else if (name == "Error") {
      out = Array();
      if (s.failed) {
        Array cause = Array::structArray({1, 1}, {"message", "identifier", "stack"});
        cause.mutableStruct().values = {Array::chars(s.message), Array::chars(s.identifier),
                                        Array::structArray({0, 1}, {"file", "name", "line"})};
        out = Array::structArray({1, 1}, {"message", "identifier", "stack", "remotecause"});
        auto& v = out.mutableStruct().values;
        v = cause.structData().values;
        v.push_back(Array::cellRow({cause}));
      }
    } else {
      return false;
    }
    return true;
  }
};

// How parfor treats the variables of its body.
template <typename Config>
class ParforPlan {
 public:
  using Expr = syntax::Expr;
  using EK = syntax::ExprKind;
  using Op = syntax::Op;
  struct Slice {
    size_t dim, count;   // the subscript that holds the loop variable, and the number of subscripts
    const Expr* offset;  // added to the loop variable, or null
    bool negative;       // the offset is subtracted
  };
  enum class Reduce { None, Plus, Times, TimesLeft, EachTimes, And, Or, Row, Column, Min, Max };

  std::map<std::string, Slice> sliced;
  std::map<std::string, Reduce> reductions;
  std::set<std::string> temporaries, used;
  bool parallel = false;

  explicit ParforPlan(const syntax::ForStmt& s) {
    if (s.var->kind != EK::Ident) return;
    m_loop = static_cast<const syntax::IdentExpr*>(s.var.get())->name;
    if (!block(s.body, 0)) return;
    static const std::set<std::string> dynamic = {"eval",  "evalin",    "evalc",     "assignin", "load",
                                                  "save",  "clear",     "clearvars", "who",      "whos",
                                                  "exist", "inputname", "input",     "keyboard"};
    for (const auto& v : m_vars) {
      if (v.first == m_loop && (v.second.whole || v.second.writes)) return;
      if (dynamic.count(v.first)) return;
      used.insert(v.first);
    }
    for (const auto& v : m_vars) {
      const Use& u = v.second;
      if (!u.whole && !u.writes) continue;
      if (u.reduce != Reduce::None && u.reduceUses == u.count && !u.mixed) {
        reductions[v.first] = u.reduce;
      } else if (u.whole) {
        if (u.early) return;  // the value of an earlier iteration may be needed
        temporaries.insert(v.first);
      } else {
        Slice slice;
        if (!findSlice(u, slice)) return;
        sliced[v.first] = slice;
      }
    }
    parallel = true;
  }

 private:
  struct Use {
    int count = 0, writes = 0, whole = 0, reduceUses = 0;
    Reduce reduce = Reduce::None;
    bool mixed = false, plain = false, early = false;  // plain: without subscripts; early: maybe before assignment
    std::vector<const syntax::IndexExpr*> steps;
  };
  std::map<std::string, Use> m_vars;
  std::string m_loop;
  std::set<std::string> m_assigned;  // surely assigned at this point of an iteration

  bool contains(const Expr* e, const std::string& name) const {
    std::set<std::string> n;
    collectNames(e, n);
    return n.count(name) > 0;
  }
  bool findSlice(const Use& u, Slice& out) const {
    if (u.plain || u.steps.empty()) return false;
    std::string form;
    for (const syntax::IndexExpr* x : u.steps) {
      if (x->type != syntax::IndexType::Paren && x->type != syntax::IndexType::Brace) return false;
      int at = -1;
      for (size_t k = 0; k < x->args.size(); ++k) {
        if (!contains(x->args[k].get(), m_loop)) continue;
        if (at >= 0) return false;
        at = int(k);
      }
      if (at < 0) return false;
      const Expr* a = x->args[size_t(at)].get();
      const std::string text = std::to_string(at) + "/" + std::to_string(x->args.size()) + ":" + syntax::toString(a);
      if (form.empty()) form = text;
      if (form != text) return false;
      out = {size_t(at), x->args.size(), nullptr, false};
      if (a->kind == EK::Ident) continue;
      if (a->kind != EK::Binary) return false;
      auto b = static_cast<const syntax::BinaryExpr*>(a);
      if (b->op != Op::Add && b->op != Op::Sub) return false;
      const bool left =
          b->lhs->kind == EK::Ident && static_cast<const syntax::IdentExpr*>(b->lhs.get())->name == m_loop;
      const bool right =
          b->rhs->kind == EK::Ident && static_cast<const syntax::IdentExpr*>(b->rhs.get())->name == m_loop;
      if (left == right || (right && b->op == Op::Sub)) return false;
      out.offset = left ? b->rhs.get() : b->lhs.get();
      out.negative = b->op == Op::Sub;
      std::set<std::string> names;
      collectNames(out.offset, names);
      for (const std::string& n : names) {
        auto v = m_vars.find(n);
        if (v != m_vars.end() && (v->second.whole || v->second.writes)) return false;
      }
    }
    return true;
  }

  void expr(const Expr* e, const std::set<std::string>& hidden) {
    if (!e) return;
    switch (e->kind) {
      case EK::Ident: {
        const std::string& n = static_cast<const syntax::IdentExpr*>(e)->name;
        if (hidden.count(n)) return;
        Use& u = m_vars[n];
        ++u.count;
        u.plain = true;
        u.early = u.early || !m_assigned.count(n);
        return;
      }
      case EK::Unary:
      case EK::Postfix:
        return expr(static_cast<const syntax::UnaryExpr*>(e)->operand.get(), hidden);
      case EK::Binary: {
        // Long chains lean to the left.
        while (e->kind == EK::Binary) {
          auto b = static_cast<const syntax::BinaryExpr*>(e);
          expr(b->rhs.get(), hidden);
          e = b->lhs.get();
        }
        return expr(e, hidden);
      }
      case EK::Range: {
        auto r = static_cast<const syntax::RangeExpr*>(e);
        expr(r->start.get(), hidden);
        expr(r->step.get(), hidden);
        return expr(r->stop.get(), hidden);
      }
      case EK::Matrix:
      case EK::Cell:
        for (const auto& row : static_cast<const syntax::MatrixExpr*>(e)->rows)
          for (const auto& x : row) expr(x.get(), hidden);
        return;
      case EK::Index:
        index(static_cast<const syntax::IndexExpr*>(e), hidden, false);
        return;
      case EK::AnonFn: {
        auto a = static_cast<const syntax::AnonFnExpr*>(e);
        std::set<std::string> inner = hidden;
        inner.insert(a->params.begin(), a->params.end());
        return expr(a->body.get(), inner);
      }
      default:
        return;
    }
  }
  void index(const syntax::IndexExpr* x, const std::set<std::string>& hidden, bool write) {
    const Expr* base = x;
    const syntax::IndexExpr* first = x;
    while (base->kind == EK::Index) {
      first = static_cast<const syntax::IndexExpr*>(base);
      for (const auto& a : first->args) expr(a.get(), hidden);
      base = first->base.get();
    }
    if (base->kind != EK::Ident) return expr(base, hidden);
    const std::string& n = static_cast<const syntax::IdentExpr*>(base)->name;
    if (hidden.count(n)) return;
    Use& u = m_vars[n];
    ++u.count;
    u.steps.push_back(first);
    u.early = u.early || !m_assigned.count(n);
    if (write) ++u.writes;
  }
  static bool isName(const Expr* e, const std::string& n) {
    return e && e->kind == EK::Ident && static_cast<const syntax::IdentExpr*>(e)->name == n;
  }
  // v = v op x, v = x op v (for * the factors go on the left), v = [v, x], v = [v; x], v = min(v, x) or v = max(v, x).
  Reduce reduction(const std::string& v, const Expr* e) const {
    if (e->kind == EK::Binary) {
      auto b = static_cast<const syntax::BinaryExpr*>(e);
      auto kind = [](Op op) {
        switch (op) {
          case Op::Add:
          case Op::Sub:
            return Reduce::Plus;
          case Op::Mul:
            return Reduce::Times;
          case Op::EMul:
            return Reduce::EachTimes;
          case Op::And:
            return Reduce::And;
          case Op::Or:
            return Reduce::Or;
          default:
            return Reduce::None;
        }
      };
      const Reduce k = kind(b->op);
      if (k == Reduce::None) return k;
      if (isName(b->rhs.get(), v) && b->op != Op::Sub && !contains(b->lhs.get(), v))
        return k == Reduce::Times ? Reduce::TimesLeft : k;
      const Expr* left = e;
      while (left->kind == EK::Binary && !left->paren) {
        auto c = static_cast<const syntax::BinaryExpr*>(left);
        if (kind(c->op) != k || contains(c->rhs.get(), v)) return Reduce::None;
        left = c->lhs.get();
      }
      return isName(left, v) ? k : Reduce::None;
    }
    if (e->kind == EK::Matrix) {
      const auto& rows = static_cast<const syntax::MatrixExpr*>(e)->rows;
      if (rows.empty() || rows[0].empty() || !isName(rows[0][0].get(), v)) return Reduce::None;
      for (size_t r = 0; r < rows.size(); ++r)
        for (size_t c = r ? 0 : 1; c < rows[r].size(); ++c)
          if (contains(rows[r][c].get(), v)) return Reduce::None;
      if (rows.size() == 1) return Reduce::Row;
      return rows[0].size() == 1 ? Reduce::Column : Reduce::None;
    }
    if (e->kind == EK::Index) {
      auto x = static_cast<const syntax::IndexExpr*>(e);
      if (x->type != syntax::IndexType::Paren || x->args.size() != 2) return Reduce::None;
      const Reduce k = isName(x->base.get(), "min")   ? Reduce::Min
                       : isName(x->base.get(), "max") ? Reduce::Max
                                                      : Reduce::None;
      const bool one = isName(x->args[0].get(), v) != isName(x->args[1].get(), v);
      const Expr* other = x->args[isName(x->args[0].get(), v) ? 1 : 0].get();
      return one && !contains(other, v) ? k : Reduce::None;
    }
    return Reduce::None;
  }
  // After alternative branches only the variables that all of them assign are surely assigned.
  struct Branches {
    std::set<std::string>& now;
    const std::set<std::string> before;
    std::set<std::string> all;
    bool any = false;
    explicit Branches(std::set<std::string>& n) : now(n), before(n) {}
    ~Branches() {
      if (any) now = all;
    }
    template <typename F>
    bool run(F f) {
      now = before;
      if (!f()) return false;
      if (!any) {
        all = now;
      } else {
        std::set<std::string> both;
        std::set_intersection(all.begin(), all.end(), now.begin(), now.end(), std::inserter(both, both.end()));
        all = both;
      }
      any = true;
      now = before;
      return true;
    }
  };
  // False when the body cannot run in parallel. depth counts the loops inside the parfor loop.
  bool block(const syntax::Block& b, int depth) {
    using syntax::StmtKind;
    for (const auto& p : b) {
      switch (p->kind) {
        case StmtKind::Expr:
          expr(static_cast<const syntax::ExprStmt&>(*p).expr.get(), {});
          break;
        case StmtKind::Assign: {
          auto& s = static_cast<const syntax::AssignStmt&>(*p);
          if (!s.multi && s.lhs.size() == 1 && s.lhs[0]->kind == EK::Ident) {
            const std::string& v = static_cast<const syntax::IdentExpr*>(s.lhs[0].get())->name;
            const Reduce k = reduction(v, s.rhs.get());
            if (k != Reduce::None) {
              Use& u = m_vars[v];
              u.mixed = u.mixed || (u.reduce != Reduce::None && u.reduce != k);
              u.reduce = k;
              u.reduceUses += 2;
            }
          }
          expr(s.rhs.get(), {});
          for (const auto& l : s.lhs) {
            if (!l) continue;
            if (l->kind == EK::Ident) {
              const std::string& v = static_cast<const syntax::IdentExpr*>(l.get())->name;
              Use& u = m_vars[v];
              ++u.count;
              ++u.whole;
              m_assigned.insert(v);
            } else if (l->kind == EK::Index) {
              index(static_cast<const syntax::IndexExpr*>(l.get()), {}, true);
            } else {
              return false;
            }
          }
          break;
        }
        case StmtKind::If: {
          auto& s = static_cast<const syntax::IfStmt&>(*p);
          Branches b(m_assigned);
          for (const auto& c : s.clauses) {
            expr(c.first.get(), {});
            if (!b.run([&] { return block(c.second, depth); })) return false;
          }
          if (!b.run([&] { return block(s.elseBody, depth); })) return false;
          break;
        }
        case StmtKind::For: {
          auto& s = static_cast<const syntax::ForStmt&>(*p);
          if (s.var->kind != EK::Ident) return false;
          Use& u = m_vars[static_cast<const syntax::IdentExpr*>(s.var.get())->name];
          ++u.count;
          ++u.whole;
          expr(s.range.get(), {});
          const std::set<std::string> before = m_assigned;  // the loop may run zero times
          m_assigned.insert(static_cast<const syntax::IdentExpr*>(s.var.get())->name);
          if (!block(s.body, depth + 1)) return false;
          m_assigned = before;
          break;
        }
        case StmtKind::While: {
          auto& s = static_cast<const syntax::WhileStmt&>(*p);
          expr(s.cond.get(), {});
          const std::set<std::string> before = m_assigned;
          if (!block(s.body, depth + 1)) return false;
          m_assigned = before;
          break;
        }
        case StmtKind::Switch: {
          auto& s = static_cast<const syntax::SwitchStmt&>(*p);
          expr(s.subject.get(), {});
          Branches b(m_assigned);
          for (const auto& c : s.cases) {
            expr(c.first.get(), {});
            if (!b.run([&] { return block(c.second, depth); })) return false;
          }
          if (!b.run([&] { return block(s.otherwise, depth); })) return false;
          break;
        }
        case StmtKind::Try: {
          auto& s = static_cast<const syntax::TryStmt&>(*p);
          Branches b(m_assigned);
          if (!b.run([&] { return block(s.body, depth); })) return false;
          if (!s.ident.empty()) {
            ++m_vars[s.ident].count;
            ++m_vars[s.ident].whole;
          }
          if (!b.run([&] {
                if (!s.ident.empty()) m_assigned.insert(s.ident);
                return block(s.catchBody, depth);
              }))
            return false;
          break;
        }
        case StmtKind::Break:
          if (depth == 0) return false;
          break;
        case StmtKind::Continue:
          break;
        default:
          return false;
      }
    }
    return true;
  }
};

}  // namespace internal

// ---- the parts of the interpreter that use the pool ----

template <typename Config>
void Interpreter<Config>::joinPool(internal::WorkerContext<Config>* w) {
  m_worker = w;
  setAudioBackend(std::make_shared<audio::NullBackend>("a worker of a parallel pool has none"));
  setUiBackend(std::make_shared<ui::NullBackend>("a worker of a parallel pool has no user interface"));
  m_output = [w](const std::string& s, bool) { w->output += s; };
}
// A worker uses the network of the program that has the pool.
template <typename Config>
void Interpreter<Config>::setNetworkBackend(net::BackendPtr b) {
  m_network = b;
  if (m_pool) m_pool->setNetwork(std::move(b));
}
template <typename Config>
net::BackendPtr Interpreter<Config>::network() {
  if (m_worker) return m_worker->pool->network();
  if (!m_network) m_network = net::defaultBackend();
  return m_network;
}
template <typename Config>
void Interpreter<Config>::endTask() {
  m_worker->group = nullptr;
  m_worker->pool->sendText(m_worker->output);
  m_worker->output.clear();
  frame().vars.clear();
  frame().links.clear();
  m_end.clear();
  m_errorStack.clear();
  runCleanups();
}
template <typename Config>
void Interpreter<Config>::applySetup(const internal::WorkerSetup<Config>& s) {
  m_path = s.path;
  m_startPath = s.startPath;
  m_installFolder = s.installFolder;
  m_folder = s.folder;
  m_pathChanged = true;
  if (m_receivedClears != s.classClears) clearClasses();
  m_receivedClears = s.classClears;
  m_maxIterations = s.maxIterations;
  for (size_t& k = m_received; k < s.definitions.size(); ++k) {
    registerFunctions(s.definitions[k]);
    for (const auto& c : s.definitions[k]->classes) defineClass(s.definitions[k], *c, c->name, "");
  }
  for (const auto& f : s.functions) addFunction(std::get<0>(f), std::get<1>(f), std::get<2>(f));
  setHostFunctionLimit(s.hostLimit);
}
template <typename Config>
std::shared_ptr<const internal::WorkerSetup<Config>> Interpreter<Config>::currentSetup() {
  indexPath();
  if (!m_setup || m_setup->pathVersion != m_pathVersion || m_setup->classClears != m_classClears ||
      m_setup->definitions.size() != m_definitions.size() || m_setup->hostVersion != m_hostVersion) {
    auto s = std::make_shared<internal::WorkerSetup<Config>>();
    s->version = m_setup ? m_setup->version + 1 : 1;
    s->pathVersion = m_pathVersion;
    s->classClears = m_classClears;
    s->hostVersion = m_hostVersion;
    s->maxIterations = m_maxIterations;
    s->path = m_path;
    s->startPath = m_startPath;
    s->installFolder = m_installFolder;
    s->folder = m_folder;
    s->definitions = m_definitions;
    s->hostLimit = m_hostLimit;
    for (const auto& f : m_hostFunctions) {
      if (m_clientOnly.count(f.first)) continue;
      Builtin run = f.second;
      if (m_hostLimit < std::numeric_limits<double>::infinity())
        run = [fn = f.second, name = std::make_shared<const std::string>(f.first)](Interpreter& in, Values& a, int n) {
          const typename internal::WorkerPool<Config>::HostCall call(*in.m_worker->pool, in.m_worker->index - 1, name);
          return fn(in, a, n);
        };
      s->functions.emplace_back(f.first, std::move(run), isSparseAware(f.first));
    }
    for (const std::string& name : m_clientOnly)
      s->functions.emplace_back(
          name,
          [name](Interpreter&, Values&, int) -> Values {
            internal::raise(
                "The function '" + name + "' can run only in the client, not on a worker of a parallel pool",
                "Eigenkleid:parallel:clientOnly");
          },
          true);
    m_setup = s;
  }
  return m_setup;
}
template <typename Config>
void Interpreter<Config>::openPool(int workers, bool threads, std::shared_ptr<internal::ClusterObject> cluster) {
  static std::atomic<int> count{0};
  if (m_pool && m_pool->open())
    internal::raise("There is already a parallel pool; delete it first", "Eigenkleid:parpool:exists");
  m_pool = internal::WorkerPool<Config>::start(workers);
  m_pool->threads = threads;
  m_pool->setNetwork(network());
  m_pool->cluster = std::move(cluster);
  m_pool->id = ++count;
}
template <typename Config>
int Interpreter<Config>::lostWorkers() {
  return internal::WorkerPool<Config>::lostWorkers;
}
template <typename Config>
void Interpreter<Config>::closePool() {
  if (!m_pool) return;
  if (m_pool->inUse())
    internal::raise("The parallel pool cannot be deleted while the program waits for it", "Eigenkleid:parpool:inUse");
  const int lost = m_pool->close(m_signal.get());
  m_pool = nullptr;
  if (lost)
    printError("Warning: " + std::to_string(lost) +
               (lost == 1 ? " worker of the parallel pool does not answer; its thread goes on alone\n"
                          : " workers of the parallel pool do not answer; their threads go on alone\n"));
}
// Runs a task of a worker. All errors end here; the result is false after one. The cleanup tasks run before the client
// hears of the end.
template <typename Config>
template <typename F>
bool Interpreter<Config>::runTask(F&& f, std::string& message, std::string& identifier, bool nested) {
  bool good = false;
  try {
    f();
    good = true;
  } catch (const Error& e) {
    message = e.message();
    identifier = e.identifier();
  } catch (const internal::Interrupted&) {
    if (!m_worker || nested) throw;
    message = "The task was cancelled";
    identifier = internal::visibleId("Eigenkleid:parallel:cancelled");
  } catch (const std::exception& e) {
    message = e.what();
  } catch (...) {
    message = "A function of the host program ended with an unknown exception";
  }
  if (m_worker) {
    try {
      runCleanups();
    } catch (...) {  // the client waits for the result, whatever happens
    }
  }
  return good;
}
template <typename Config>
void Interpreter<Config>::checkWorker() {
  if (m_pool && m_pool->pending() && !m_pumping) {
    m_pumping = true;
    struct Reset {
      bool& b;
      ~Reset() { b = false; }
    } reset{m_pumping};
    const Isolated keep(*this);
    const auto pool = m_pool;  // a callback can delete it
    pool->pump(*this);
  }
}
// A value of a data queue, on the client.
template <typename Config>
void Interpreter<Config>::deliver(const std::shared_ptr<internal::DataQueueState>& q, const Array& v) {
  if (m_worker) return m_worker->pool->sendValue(q, v);
  if (q->callbacks.empty()) {
    std::lock_guard<std::mutex> lock(q->mutex);
    q->items.push_back(v);
    return;
  }
  const std::vector<Array> list = q->callbacks;
  for (const Array& f : list) callValue(f, {importValue(v)}, 0);
}

// Copies the parts of a value that belong to this interpreter, so that another one can take them.
template <typename Config>
Array Interpreter<Config>::exportValue(const Array& a) {
  Port port;
  Array r;
  try {
    r = portValue(a, port);
  } catch (...) {
    for (const ObjectPtr& p : port.nodes) p->unlink();
    throw;
  }
  if (!port.cyclic) return r;
  auto c = std::make_shared<internal::PortedCycle>();
  c->value = r;
  c->nodes = std::move(port.nodes);
  return Array::object(c);
}
template <typename Config>
Array Interpreter<Config>::importValue(const Array& a) {
  Port port;
  port.import = true;
  if (a.is(ClassId::Object) && a.template data<ObjectPtr>().size() == 1)
    if (auto* c = dynamic_cast<const internal::PortedCycle*>(a.object().get())) return portValue(c->value, port);
  return portValue(a, port);
}
template <typename Config>
Array Interpreter<Config>::portValue(const Array& a, Port& port) {
  const internal::Nested nested;
  const bool import = port.import;
  auto& seen = port.seen;
  auto map = [&](const Array& x) { return portValue(x, port); };
  // A copy that can refer to itself: the interpreter that takes it, or the value on its way, cuts its references.
  auto keep = [&](const ObjectPtr& p) {
    if (import)
      watch(p);
    else
      port.nodes.push_back(p);
  };
  if (a.is(ClassId::Cell)) {
    if (std::none_of(a.data<Array>().begin(), a.data<Array>().end(), &Interpreter::isBound)) return a;
    std::vector<Array> v;
    for (const Array& x : a.data<Array>()) v.push_back(map(x));
    return Array::make(ClassId::Cell, a.dims(), std::move(v));
  }
  if (a.is(ClassId::Struct)) {
    const auto& old = a.structData().values;
    if (std::none_of(old.begin(), old.end(), &Interpreter::isBound)) return a;
    Array r = a;
    std::vector<Array> v;
    for (const Array& x : old) v.push_back(map(x));
    r.mutableStruct().values = std::move(v);
    return r;
  }
  if (a.is(ClassId::FunctionHandle) && !a.isEmpty()) {
    auto h = std::make_shared<FunctionHandle>(*a.handle());
    h->outer = nullptr;
    for (auto& c : h->captured) c.second = map(c.second);
    if (import && h->scope) h->scope = ownFunction(*static_cast<const UserFunction*>(h->scope.get()));
    return Array::handle(h);
  }
  if (!a.is(ClassId::Object)) return a;
  auto one = [&](const ObjectPtr& p) -> ObjectPtr {
    if (!p) return p;
    auto known = seen.find(p.get());
    if (known != seen.end()) {
      port.cyclic = port.cyclic || port.open.count(p.get()) > 0;
      return known->second;
    }
    auto* o = dynamic_cast<const internal::ClassObject*>(p.get());
    if (ObjectPtr r = p->portedShell()) {
      seen[p.get()] = r;
      keep(r);
      port.open.insert(p.get());
      r->remap(map);
      port.open.erase(p.get());
      return r;
    }
    if (!o) {
      ObjectPtr r = p->ported(map);
      if (!r)
        internal::raise("Values of class " + p->className() + " cannot be sent to or from a worker",
                        "Eigenkleid:parallel:notPortable");
      if (auto* b = dynamic_cast<internal::BoundHandle<Config>*>(r.get())) b->owner = import ? this : nullptr;
      // A constant that holds a Composite has the value of the worker that reads it.
      if (auto* c = dynamic_cast<internal::ConstantObject*>(r.get()))
        if (import && m_worker && c->value.is(ClassId::Object))
          if (auto v = std::dynamic_pointer_cast<const internal::CompositeObject>(c->value.object())) {
            const size_t k = size_t(m_worker->group ? m_worker->groupIndex : m_worker->index - 1);
            const Array own = k < v->values.size() ? v->values[k] : Array();
            c->value = own;
          }
      return seen[p.get()] = r;
    }
    auto n = std::make_shared<internal::ClassObject>();
    seen[p.get()] = n;
    n->label = o->label;
    n->base = o->base;
    n->deleted = o->deleted;
    n->cls = o->cls;
    if (import) {
      std::shared_ptr<ClassInfo> c = ownClass(static_cast<const ClassInfo&>(*o->cls));
      if (!c || c->propNames != o->cls->propNames)
        internal::raise("Class '" + o->cls->name + "' is not known to the worker", "Eigenkleid:parallel:noClass");
      if (!o->label.empty()) return seen[p.get()] = enumMember(*c, o->label).object();
      n->cls = c;
      if (c->handle) {
        const Method* d = methodOf(*c, "delete");
        n->wantsDelete = d && d->fn;
        n->queue = m_cleanups;
      }
    }
    if (n->cls->handle) keep(n);
    port.open.insert(p.get());
    for (const Array& v : o->values) n->values.push_back(map(v));
    port.open.erase(p.get());
    return n;
  };
  const auto& d = a.data<ObjectPtr>();
  if (d.size() == 1) return Array::objectsLike(one(d[0]), a.dims());
  std::vector<ObjectPtr> v;
  for (const ObjectPtr& p : d) v.push_back(one(p));
  return classArray(a.dims(), std::move(v));
}
// The function of this interpreter that corresponds to one of another interpreter.
template <typename Config>
std::shared_ptr<typename Interpreter<Config>::UserFunction> Interpreter<Config>::ownFunction(const UserFunction& f) {
  const std::string key = f.file + "|" + (f.cls ? f.cls->name : "") + "|" + (f.def ? f.def->name : "");
  auto known = m_ownFunctions.find(key);
  if (known != m_ownFunctions.end()) return known->second;
  std::vector<std::shared_ptr<UserFunction>> start;
  if (f.cls) {
    std::shared_ptr<ClassInfo> c = ownClass(*f.cls);
    if (c && f.def) methodOf(*c, f.def->name);
    if (c)
      for (const auto& m : c->methods) start.push_back(m.second.fn);
    if (c) start.push_back(c->ctor);
  } else if (!f.file.empty()) {
    const std::string name = std::filesystem::path(f.file).stem().string();
    auto u = m_userFunctions.find(name);
    Resolved r;
    if (u != m_userFunctions.end() && u->second->file == f.file)
      start.push_back(u->second);
    else if (auto made = functionFromFile(f.file, name, r))
      start.push_back(made);
    else if (r.user)
      start.push_back(r.user);
  } else if (f.def) {
    auto u = m_userFunctions.find(f.def->name);
    if (u != m_userFunctions.end()) start.push_back(u->second);
    if (const auto* s = scriptFunction(f.def->name)) start.push_back(*s);
  }
  if (!f.def) return start.empty() ? nullptr : m_ownFunctions[key] = start.back();
  std::set<const UserFunction*> seen;
  while (!start.empty()) {
    std::shared_ptr<UserFunction> u = start.back();
    start.pop_back();
    if (!u || !seen.insert(u.get()).second) continue;
    if (f.def && u->def && u->def->name == f.def->name) return m_ownFunctions[key] = u;
    for (const auto& l : u->locals) start.push_back(l.second);
  }
  return nullptr;
}

// The variables that the code of a parfor or spmd body can read, ready for the workers.
template <typename Config>
typename Interpreter<Config>::RemoteCode Interpreter<Config>::remoteCode(const syntax::Block& body,
                                                                         const std::set<std::string>& names) {
  RemoteCode c;
  c.body = &body;
  c.program = m_program;
  c.scope = frame().scope;
  c.inFunction = frame().fn != nullptr;
  c.nargin = frame().nargin;
  c.nargout = frame().nargout;
  c.imports = frame().imports;
  for (const std::string& n : names)
    if (Array* v = findVar(n)) c.vars[n] = exportValue(*v);
  return c;
}
// On a worker: runs f in a workspace with the variables of the client.
template <typename Config>
template <typename F>
void Interpreter<Config>::inRemoteFrame(const RemoteCode& c, F&& f) {
  auto w = std::make_shared<Frame>();
  std::shared_ptr<UserFunction> scope = c.scope ? ownFunction(*c.scope) : nullptr;
  w->scope = scope.get();
  if (c.inFunction) w->fn = scope.get();
  w->nargin = c.nargin;
  w->nargout = c.nargout;
  w->imports = c.imports;
  FrameGuard g(*this, w);
  ProgramGuard pg(*this, c.program);
  for (const auto& v : c.vars) w->vars[v.first] = importValue(v.second);
  f();
}
template <typename Config>
bool Interpreter<Config>::canRunRemotely(const std::set<std::string>& used) const {
  const Frame& f = *m_frames.back();
  if (!m_pool || !m_pool->open() || f.outer || f.maker || !f.links.empty()) return false;
  if (f.fn)
    for (const auto& n : f.fn->def->nested)
      if (used.count(n->name)) return false;
  return true;
}

template <typename Config>
bool Interpreter<Config>::parallelFor(const syntax::ForStmt& x) {
  using Plan = internal::ParforPlan<Config>;
  using Reduce = typename Plan::Reduce;
  struct Part {
    std::map<std::string, Array> slices, reduced;
    std::map<std::string, std::vector<std::vector<Eigen::Index>>> at;
  };
  struct Shared {  // belongs to the tasks too, which can be left behind (finishOnPool)
    explicit Shared(const syntax::ForStmt& s) : plan(s) {}
    const Plan plan;
    RemoteCode code;
    std::string loop;
    std::vector<double> iter;
    std::map<std::string, Eigen::Index> offsets;  // of the zero-based subscript
    std::vector<Part> parts;
    std::atomic<size_t> next{0};
    std::atomic<int> left{0};
    size_t failedAt = std::numeric_limits<size_t>::max();
    std::string message, identifier;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
    void clear() {
      code.vars.clear();
      parts.clear();
    }
  };
  const internal::SharedByTasks<Shared> own(x);
  const auto& state = own.data;
  Shared& shared = *state;
  const Plan& plan = shared.plan;
  if (!plan.parallel || !canRunRemotely(plan.used)) return false;
  int limit = m_pool->size();
  if (x.limit) {
    Array m = evalExpr(x.limit.get());
    if (!isArithmeticClass(m.classId()) || m.numel() != 1) return false;
    limit = int(std::min(double(limit), m.scalarDouble()));
  }
  Array range = evalExpr(x.range.get());
  if (limit < 1 || !range.is(ClassId::Double) || range.isComplex() || range.isSparse() || range.dim(0) != 1 ||
      range.numel() < 2 || range.ndims() != 2)
    return false;
  const std::vector<double>& iter = shared.iter = range.data<double>();
  for (size_t k = 0; k < iter.size(); ++k)
    if (iter[k] != std::floor(iter[k]) || (k && iter[k] != iter[k - 1] + 1)) return false;
  for (const auto& s : plan.sliced) {
    double c = 0;
    if (s.second.offset) {
      Array v = evalExpr(s.second.offset);
      if (!isArithmeticClass(v.classId()) || v.numel() != 1) return false;
      c = v.scalarDouble() * (s.second.negative ? -1 : 1);
    }
    if (c != std::floor(c) || iter[0] + c < Config::indexBase) return false;
    shared.offsets[s.first] = Eigen::Index(c) - Config::indexBase;
  }
  shared.code = remoteCode(x.body, plan.used);
  shared.loop = static_cast<const syntax::IdentExpr*>(x.var.get())->name;
  // Each worker keeps its own copy of the sliced arrays for a chunk, so large ones get fewer chunks.
  Eigen::Index large = 0;
  for (const auto& s : plan.sliced)
    if (Array* v = findVar(s.first)) large = std::max(large, v->numel());
  const size_t n = iter.size();
  const size_t chunks = std::min(n, size_t(limit) * (large > 100000 ? 1 : 4));
  shared.parts.resize(chunks);
  const int runners = int(std::min(size_t(limit), chunks));
  shared.left = runners;

  static constexpr auto runChunk = [](Interpreter& in, Shared& shared, size_t c) {
    const Plan& plan = shared.plan;
    const RemoteCode& code = shared.code;
    const std::vector<double>& iter = shared.iter;
    const auto pool = in.m_worker->pool;
    const size_t n = iter.size(), chunks = shared.parts.size();
    const size_t from = c * n / chunks, to = (c + 1) * n / chunks;
    size_t now = from;
    const auto work = [&] {
      in.inRemoteFrame(code, [&] {
        auto& vars = in.frame().vars;
        for (const auto& r : plan.reductions) {
          switch (r.second) {
            case Reduce::Plus:
              vars[r.first] = Array::scalar(0);
              break;
            case Reduce::Times:
            case Reduce::TimesLeft:
            case Reduce::EachTimes:
              vars[r.first] = Array::scalar(1);
              break;
            case Reduce::And:
              vars[r.first] = Array::logical(true);
              break;
            case Reduce::Or:
              vars[r.first] = Array::logical(false);
              break;
            case Reduce::Row:
            case Reduce::Column:
              vars[r.first] = Array();
              break;
            default:
              break;
          }
        }
        for (; now < to; ++now) {
          for (const std::string& t : plan.temporaries) vars.erase(t);
          vars[shared.loop] = Array::scalar(iter[now]);
          in.execBlock(*code.body);
        }
        Part& part = shared.parts[c];
        for (const auto& r : plan.reductions) {
          auto v = vars.find(r.first);
          if (v != vars.end()) part.reduced[r.first] = in.exportValue(v->second);
        }
        for (const auto& s : plan.sliced) {
          auto v = vars.find(s.first);
          if (v == vars.end()) continue;
          const Array& a = v->second;
          Dims ed = I::effectiveDims(a.dims(), s.second.count);
          std::vector<internal::Subscript> subs(s.second.count);
          std::vector<std::vector<Eigen::Index>> at(s.second.count);
          for (size_t d = 0; d < subs.size(); ++d) {
            if (d == s.second.dim) {
              for (size_t k = from; k < to; ++k) {
                const Eigen::Index i = Eigen::Index(iter[k]) + shared.offsets.at(s.first);
                if (i < ed[d]) at[d].push_back(i);
              }
            } else {
              at[d].resize(size_t(ed[d]));
              std::iota(at[d].begin(), at[d].end(), Eigen::Index(0));
            }
            subs[d].idx = at[d];
            subs[d].shape = {1, Eigen::Index(at[d].size())};
          }
          if (at[s.second.dim].empty()) continue;
          part.slices[s.first] = in.exportValue(I::index(a, subs));
          part.at[s.first] = std::move(at);
        }
      });
    };
    std::string message, identifier;
    if (in.runTask(work, message, identifier)) return;
    {
      std::lock_guard<std::mutex> lock(pool->mutex);
      if (now < shared.failedAt && !(shared.failedAt != std::numeric_limits<size_t>::max() &&
                                     identifier == internal::visibleId("Eigenkleid:parallel:cancelled"))) {
        shared.failedAt = now;
        shared.message = message;
        shared.identifier = identifier;
      }
    }
    pool->cancel(shared.stop);  // the other iterations
  };
  for (int r = 0; r < runners; ++r)
    m_pool->submit(
        [state](Interpreter& in) {
          Shared& shared = *state;
          for (size_t c = shared.next++; c < shared.parts.size() && !shared.stop->load(); c = shared.next++)
            runChunk(in, shared, c);
          std::lock_guard<std::mutex> lock(in.m_worker->pool->mutex);
          --shared.left;
        },
        shared.stop, currentSetup());
  finishOnPool(shared.left, shared.stop);
  {
    std::lock_guard<std::mutex> lock(m_pool->mutex);
    if (shared.failedAt != std::numeric_limits<size_t>::max())
      internal::raise(shared.message, shared.identifier.empty() ? "Eigenkleid:parfor:failed" : shared.identifier);
  }

  for (const auto& s : plan.sliced)
    for (Part& p : shared.parts) {
      auto v = p.slices.find(s.first);
      if (v == p.slices.end()) continue;
      Array slice = importValue(v->second);
      p.slices.erase(v);
      mergeSlice(varRef(s.first), slice, p.at[s.first]);
    }
  for (const auto& r : plan.reductions) {
    Values items;
    if (Array* v = findVar(r.first)) {
      if (r.second != Reduce::Min && r.second != Reduce::Max) items.push_back(*v);
    } else {
      internal::raise("Undefined function or variable '" + r.first + "'", "Eigenkleid:UndefinedFunction");
    }
    for (Part& p : shared.parts) {
      auto v = p.reduced.find(r.first);
      if (v != p.reduced.end()) items.push_back(importValue(v->second));
    }
    Array total;
    if (r.second == Reduce::Row || r.second == Reduce::Column) {
      total = concat(r.second == Reduce::Row ? 2 : 1, items);
    } else {
      total = items.at(0);
      for (size_t k = 1; k < items.size(); ++k) {
        if (r.second == Reduce::Min || r.second == Reduce::Max)
          total = call(r.second == Reduce::Min ? "min" : "max", {total, items[k]}).at(0);
        else
          total = r.second == Reduce::TimesLeft ? binary(Op::Mul, items[k], total)
                                                : binary(r.second == Reduce::Plus        ? Op::Add
                                                         : r.second == Reduce::Times     ? Op::Mul
                                                         : r.second == Reduce::EachTimes ? Op::EMul
                                                         : r.second == Reduce::And       ? Op::And
                                                                                         : Op::Or,
                                                         total, items[k]);
      }
    }
    varRef(r.first) = total;
  }
  return true;
}
// Waits for the tasks of parfor or spmd, of which left did not end; when a callback fails they are stopped first. Tasks
// can be left behind after a call of the host program that is over the limit: then there is an error here, or stop is
// set because of another one.
template <typename Config>
void Interpreter<Config>::finishOnPool(std::atomic<int>& left, const std::shared_ptr<std::atomic<bool>>& stop) {
  typename internal::WorkerPool<Config>::HostName host;
  m_pool->hostLimit = m_hostLimit;
  const auto finish = [&] {
    // A task that did not start does not wait for a worker that is busy with something else.
    const auto stopped = [&] { return (left -= m_pool->withdraw(stop)) == 0; };
    const auto name = m_pool->waitForCancelled(stopped, stop, m_signal.get());
    if (name && !host) printError("Warning: The function '" + *name + "' of the host program still runs on a worker\n");
  };
  try {
    m_pool->waitUntil(*this,
                      [&] { return stop->load() || left == 0 || (host = m_pool->blocking(stop, false)) != nullptr; });
  } catch (...) {
    m_pool->cancel(stop);
    finish();
    throw;
  }
  if (left == 0) return;
  if (host) m_pool->cancel(stop);
  finish();
  if (host)
    internal::raise("The function '" + *host + "' of the host program did not return on a worker within " +
                        internal::Ops<Config>::numberText(m_hostLimit) + " s",
                    "Eigenkleid:parallel:hostFunction");
}
template <typename Config>
void Interpreter<Config>::mergeSlice(Array& target, Array& slice, const std::vector<std::vector<Eigen::Index>>& at) {
  if (isDeletion(target)) {
    if (slice.is(ClassId::Cell)) target = Array::cell({0, 0});
    if (slice.is(ClassId::Struct)) target = Array::structArray({0, 0}, slice.structData().fields);
    if (slice.is(ClassId::Object)) target = classArray({0, 0}, {});
  }
  if (target.is(ClassId::Struct) && slice.is(ClassId::Struct)) {
    for (const std::string& f : std::vector<std::string>(slice.structData().fields))
      if (target.structData().find(f) < 0) I::addField(target, f);
    for (const std::string& f : std::vector<std::string>(target.structData().fields))
      if (slice.structData().find(f) < 0) I::addField(slice, f);
  }
  std::vector<internal::Subscript> subs(at.size());
  for (size_t d = 0; d < at.size(); ++d) {
    subs[d].idx = at[d];
    subs[d].shape = {1, Eigen::Index(at[d].size())};
  }
  I::assign(target, subs, slice);
}

template <typename Config>
bool Interpreter<Config>::parallelSpmd(const syntax::SpmdStmt& x, const std::set<std::string>& used,
                                       const std::set<std::string>& assigned) {
  using internal::CompositeObject;
  if (!canRunRemotely(used)) return false;
  int n = m_pool->size();
  if (!x.args.empty()) {
    double most = evalExpr(x.args.back().get()).scalarDouble();
    if (most < 1) return false;
    if (x.args.size() > 1 && evalExpr(x.args[0].get()).scalarDouble() > n)
      internal::raise("The pool has too few workers for this spmd block", "Eigenkleid:spmd:notEnoughWorkers");
    n = int(std::min(double(n), most));
  }
  struct Shared {  // belongs to the tasks too, which can be left behind (finishOnPool)
    RemoteCode code;
    std::set<std::string> assigned;
    std::atomic<int> left{0};
    std::vector<std::map<std::string, Array>> results;
    std::string message, identifier;
    bool failed = false;
    std::shared_ptr<std::atomic<bool>> stop = std::make_shared<std::atomic<bool>>(false);
    void clear() {
      code.vars.clear();
      results.clear();
    }
  };
  const internal::SharedByTasks<Shared> own;
  const auto& state = own.data;
  Shared& shared = *state;
  shared.code = remoteCode(x.body, used);
  shared.assigned = assigned;
  shared.left = n;
  shared.results.resize(size_t(n));
  auto group = std::make_shared<internal::SpmdGroup>(n);
  group->stop = shared.stop;
  for (int k = 0; k < n; ++k)
    m_pool->submit(
        [state, group, k](Interpreter& in) {
          Shared& shared = *state;
          const auto pool = in.m_worker->pool;
          in.m_worker->group = group;
          in.m_worker->groupIndex = k;
          std::string message, identifier;
          const auto work = [&] {
            in.inRemoteFrame(shared.code, [&] {
              auto& vars = in.frame().vars;
              for (auto v = vars.begin(); v != vars.end();) {
                auto c = v->second.is(ClassId::Object)
                             ? std::dynamic_pointer_cast<const CompositeObject>(v->second.object())
                             : nullptr;
                if (c && size_t(k) < c->values.size() && c->has[size_t(k)]) {
                  Array value = c->values[size_t(k)];
                  v->second = value;
                } else if (c) {
                  v = vars.erase(v);
                  continue;
                }
                ++v;
              }
              in.execBlock(*shared.code.body);
              for (const std::string& a : shared.assigned) {
                auto v = vars.find(a);
                if (v != vars.end()) shared.results[size_t(k)][a] = in.exportValue(v->second);
              }
            });
          };
          const std::string cancelled = internal::visibleId("Eigenkleid:parallel:cancelled");
          // A task that waited for a worker that was left behind must not begin, which is a result of another error.
          const bool late = shared.stop->load();
          if (late) message = "The task was cancelled", identifier = cancelled;
          const bool failed = late || !in.runTask(work, message, identifier);
          if (failed) {
            // The error of a worker ends the block on the others, whose errors are only a result of it.
            const auto result = [&](const std::string& id) {
              return id == internal::visibleId("Eigenkleid:spmd:aborted") || id == cancelled;
            };
            std::lock_guard<std::mutex> lock(pool->mutex);
            if (!shared.failed || (result(shared.identifier) && !result(identifier))) {
              shared.failed = true;
              shared.message = "Error on worker " + std::to_string(k + 1) + ": " + message;
              shared.identifier = identifier;
            }
          }
          group->leave(k, failed);  // after the record, so that an error comes before those that follow from it
          if (failed) pool->cancel(shared.stop);
          std::lock_guard<std::mutex> lock(pool->mutex);
          --shared.left;
        },
        shared.stop, currentSetup(), k);
  finishOnPool(shared.left, shared.stop);
  {
    std::lock_guard<std::mutex> lock(m_pool->mutex);
    if (shared.failed)
      internal::raise(shared.message, shared.identifier.empty() ? "Eigenkleid:spmd:failed" : shared.identifier);
  }
  for (const std::string& a : assigned) {
    auto c = std::make_shared<CompositeObject>();
    bool any = false;
    for (int k = 0; k < n; ++k) {
      auto v = shared.results[size_t(k)].find(a);
      const bool has = v != shared.results[size_t(k)].end();
      any = any || has;
      c->has.push_back(has);
      c->values.push_back(has ? importValue(v->second) : Array());
    }
    if (any) varRef(a) = Array::object(c);
  }
  return true;
}

namespace internal {

template <typename Config>
void Lib<Config>::registerParallel(In& in) {
  using B = typename In::Builtin;
  using Pool = WorkerPool<Config>;
  using Future = FutureObject<Config>;
  auto def = [&](const char* name, B f) { in.addFunction(name, std::move(f), true); };
  static const auto as = [](const Array& a, auto* tag) {
    using T = std::remove_pointer_t<decltype(tag)>;
    return a.is(ClassId::Object) && !a.data<ObjectPtr>().empty() ? std::dynamic_pointer_cast<T>(a.data<ObjectPtr>()[0])
                                                                 : std::shared_ptr<T>();
  };
  // The environment variable EIGENKLEID_WORKERS, setDefaultWorkers, or the number of hardware threads.
  static const auto defaultWorkers = [] {
    const std::string v = Environment::get("EIGENKLEID_WORKERS").value_or("");
    char* end = nullptr;
    const long n = std::strtol(v.c_str(), &end, 10);
    if (n > 0 && n <= 4096 && !*end) return double(n);
    const int own = defaultWorkersValue.load(std::memory_order_relaxed);
    return double(own > 0 ? unsigned(own) : std::max(1u, std::thread::hardware_concurrency()));
  };
  static const auto makeCluster = [](const std::string& profile) {
    auto c = std::make_shared<ClusterObject>();
    std::string dir = host::fs::temp_directory_path().string();
    c->values["Profile"] = Array::chars(profile);
    c->values["NumWorkers"] = number(defaultWorkers());
    c->values["NumThreads"] = number(1);
    c->values["JobStorageLocation"] = Array::chars((std::filesystem::path(dir) / "eigenkleid_parallel_jobs").string());
    c->values["AdditionalProperties"] = Array::structArray({1, 1}, {});
    return c;
  };
  static const auto poolArray = [](In& in) {
    if (!in.pool() || !in.pool()->open()) return Array();
    ObjectPtr& handle = in.pool()->handle;
    if (!handle) {
      auto p = std::make_shared<PoolObject<Config>>();
      p->pool = in.pool();
      p->owner = &in;
      p->threads = in.pool()->threads;
      handle = p;
    }
    return Array::object(handle);
  };
  static const auto openPool = [](In& in, Values& a) {
    if (in.worker() && in.worker()->pool->threads)
      raise("A worker of a thread pool cannot start a parallel pool", "Eigenkleid:parpool:onWorker");
    std::shared_ptr<ClusterObject> cluster;
    int n = 0;
    bool threads = false;
    for (size_t k = 0; k < a.size(); ++k) {
      if (auto c = as(a[k], static_cast<ClusterObject*>(nullptr))) {
        cluster = c;
      } else if (isText(a[k])) {
        std::string s = a[k].text(), l = lower(s);
        if (l == "idletimeout" || l == "spmdenabled" || l == "attachedfiles" || l == "autoaddclientpath") {
          ++k;
          continue;
        }
        threads = l == "threads";
        cluster = makeCluster(s);
      } else {
        if (a[k].isEmpty() || !isArithmeticClass(a[k].classId()))
          raise("parpool: invalid argument", "Eigenkleid:parpool:badInput");
        double w = a[k].template elementAs<double>(a[k].numel() - 1);
        if (!(w >= 1) || w != std::floor(w) || w > 512)
          raise("parpool: the number of workers must be an integer from 1 to 512", "Eigenkleid:parpool:badInput");
        n = int(w);
      }
    }
    if (!cluster) cluster = makeCluster("Processes");
    if (!n) n = toInt(cluster->values["NumWorkers"]);
    if (n < 1 || n > 4096)
      raise("parpool: the number of workers of the cluster is not valid", "Eigenkleid:parpool:badInput");
    in.openPool(n, threads, cluster);
    return poolArray(in);
  };
  def("parcluster", [](In&, Values& a, int) {
    nargs(a, 0, 1);
    return one(Array::object(makeCluster(a.empty() ? "Processes" : text(a[0], "Profile"))));
  });
  def("parpool", [](In& in, Values& a, int nargout) -> Values {
    Array p = openPool(in, a);
    if (nargout == 0) return {};
    return one(p);
  });
  def("gcp", [](In& in, Values& a, int) {
    nargs(a, 0, 1);
    Array p = poolArray(in);
    Values none;
    if (p.is(ClassId::Object) || in.worker() || (!a.empty() && lower(text(a[0], "Option")) == "nocreate"))
      return one(p);
    return one(openPool(in, none));
  });
  // ---- futures ----
  static std::atomic<int> futures{0};
  static const auto launch = [](In& in, const Array& f, Values args, int nout, int worker) {
    auto o = std::make_shared<Future>();
    o->owner = &in;
    std::shared_ptr<FutureState> s = o->state;
    s->id = ++futures;
    s->nargout = nout;
    s->function = f.is(ClassId::FunctionHandle) ? f.handle()->text : f.text();
    auto shared = std::make_shared<std::pair<Array, Values>>(in.exportValue(f), Values());
    for (const Array& a : args) shared->second.push_back(in.exportValue(a));
    auto run = [s, shared, nout, caller = &in](In& w) {
      std::unique_lock<std::mutex> lock;
      Pool* pool = w.worker() ? w.worker()->pool : nullptr;
      if (pool) {
        lock = std::unique_lock<std::mutex>(pool->mutex);
        if (s->state == FutureState::Finished) return;
        s->state = FutureState::Running;
        lock.unlock();
      }
      std::vector<Array> out;
      std::string message, identifier;
      const auto work = [&] {
        Values v;
        for (const Array& a : shared->second) v.push_back(w.importValue(a));
        out = w.callValue(w.importValue(shared->first), std::move(v), nout);
        if (int(out.size()) < nout) raise("The function gives too few outputs", "Eigenkleid:TooManyOutputs");
        out.resize(size_t(nout));
        for (Array& a : out) a = w.exportValue(a);
      };
      const bool failed = !w.runTask(work, message, identifier, &w == caller);
      if (pool) lock.lock();
      s->failed = failed;
      s->message = message;
      s->identifier = identifier;
      if (!failed) s->outputs = std::move(out);
      if (w.worker()) s->diary = w.worker()->output;
      s->state = FutureState::Finished;
    };
    if (!in.pool()) {
      run(in);
    } else {
      if (in.pool()->waiting() >= Config::maxTasks)
        raise("parfeval: too many tasks wait for the workers", "Eigenkleid:parfeval:tooMany");
      o->pool = in.pool();
      s->state = FutureState::Queued;
      in.pool()->submit(run, s->stop, in.currentSetup(), worker);
    }
    return Array::object(o);
  };
  for (bool all : {false, true})
    def(all ? "parfevalOnAll" : "parfeval", [all](In& in, Values& a, int) {
      const bool given = !a.empty() && (as(a[0], static_cast<PoolObject<Config>*>(nullptr)) ||
                                        (!a[0].is(ClassId::FunctionHandle) && !isText(a[0]) && a[0].isEmpty()));
      if (given) a.erase(a.begin());
      if (a.size() < 2 || !(a[0].is(ClassId::FunctionHandle) || isText(a[0])))
        raise("parfeval: a function and the number of outputs are needed", "Eigenkleid:parfeval:badInput");
      int nout = int(count(a[1], "Number of outputs"));
      if (!in.worker() && !(in.pool() && in.pool()->open())) {
        Values none;
        openPool(in, none);
      }
      Values args(a.begin() + 2, a.end());
      if (!all || !in.pool()) return one(launch(in, a[0], args, nout, -1));
      if (nout) raise("parfevalOnAll: outputs are not supported", "Eigenkleid:parfeval:notSupported");
      std::vector<ObjectPtr> v;
      for (int k = 0; k < in.pool()->size(); ++k) v.push_back(launch(in, a[0], args, nout, k).object());
      Eigen::Index n = Eigen::Index(v.size());
      return one(Array::make(ClassId::Object, {1, n}, std::move(v)));
    });
  static const auto futureList = [](const Array& a) {
    std::vector<std::shared_ptr<Future>> v;
    if (a.is(ClassId::Object) && !a.isEmpty())
      for (const ObjectPtr& p : a.data<ObjectPtr>()) v.push_back(std::dynamic_pointer_cast<Future>(p));
    if (std::find(v.begin(), v.end(), nullptr) != v.end() || (!a.isEmpty() && v.empty()))
      raise("The argument must be a future", "Eigenkleid:parallel:notFuture");
    return v;
  };
  static const auto waitFor = [](In& in, const std::vector<std::shared_ptr<Future>>& f, double seconds, int state) {
    auto ready = [&] {
      return std::all_of(f.begin(), f.end(), [&](const auto& x) { return int(x->state->state) >= state; });
    };
    if (ready()) return true;
    if (!in.pool() || !in.pool()->open())
      raise("The parallel pool of the future is closed", "Eigenkleid:parallel:poolClosed");
    return in.pool()->waitUntil(in, ready, seconds);
  };
  static const auto check = [](const FutureState& s) {
    if (s.failed) raise(s.message, s.identifier.empty() ? "Eigenkleid:parallel:executionError" : s.identifier);
  };
  def("fetchOutputs", [](In& in, Values& a, int nargout) {
    nargs(a, 1, 3);
    bool uniform = true;
    if (a.size() == 3) uniform = O::isTrue(a[2]);
    auto f = futureList(a[0]);
    waitFor(in, f, std::numeric_limits<double>::infinity(), FutureState::Finished);
    Values out;
    for (int k = 0; k < std::max(nargout, 1); ++k) {
      std::vector<Array> parts;
      for (const auto& x : f) {
        check(*x->state);
        x->state->read = true;
        if (size_t(k) >= x->state->outputs.size()) {
          if (nargout == 0 && k == 0) return Values{};
          raise("fetchOutputs: too many output arguments", "Eigenkleid:TooManyOutputs");
        }
        parts.push_back(in.importValue(x->state->outputs[size_t(k)]));
      }
      if (uniform) {
        out.push_back(parts.size() == 1 ? parts[0] : in.callLibrary("vertcat", parts).at(0));
      } else {
        Eigen::Index n = Eigen::Index(parts.size());
        out.push_back(Array::make(ClassId::Cell, {n, 1}, std::move(parts)));
      }
    }
    return out;
  });
  // [index, outputs...] of the next future that is finished and was not read.
  def("fetchNext", [](In& in, Values& a, int nargout) {
    nargs(a, 1, 2);
    auto f = futureList(a[0]);
    const double seconds = a.size() > 1 ? num(a[1]) : std::numeric_limits<double>::infinity();
    if (std::all_of(f.begin(), f.end(), [](const auto& x) { return x->state->read; }))
      raise("fetchNext: there are no unread futures", "Eigenkleid:fetchNext:nothingLeft");
    size_t found = f.size();
    auto ready = [&] {
      for (size_t k = 0; k < f.size(); ++k)
        if (f[k]->state->state == FutureState::Finished && !f[k]->state->read) {
          found = k;
          return true;
        }
      return false;
    };
    if (in.pool() && in.pool()->open())
      in.pool()->waitUntil(in, ready, seconds);
    else
      ready();
    if (found == f.size()) return Values(size_t(std::max(nargout, 1)), Array());
    f[found]->state->read = true;
    Values out{number(double(found + 1) - 1 + Config::indexBase)};
    if (nargout > 1) {
      check(*f[found]->state);
      for (const Array& x : f[found]->state->outputs) out.push_back(in.importValue(x));
    }
    if (int(out.size()) < nargout) raise("fetchNext: too many output arguments", "Eigenkleid:TooManyOutputs");
    out.resize(size_t(std::max(nargout, 1)));
    return out;
  });
  def("wait", [](In& in, Values& a, int nargout) -> Values {
    nargs(a, 1, 3);
    std::string state = a.size() > 1 ? lower(text(a[1], "State")) : "finished";
    if (state != "finished" && state != "running")
      raise("wait: the state must be 'finished' or 'running'", "Eigenkleid:wait:badState");
    bool ok = waitFor(in, futureList(a[0]), a.size() > 2 ? num(a[2]) : std::numeric_limits<double>::infinity(),
                      state == "running" ? FutureState::Running : FutureState::Finished);
    if (nargout == 0) return {};
    return one(boolean(ok));
  });
  static const auto cancelFutures = [](In& in, const Array& a) {
    for (const auto& x : futureList(a)) {
      const std::shared_ptr<Pool> pool = in.pool() ? in.pool() : x->pool.lock();
      if (!pool) continue;
      pool->cancel(x->state->stop);
      std::lock_guard<std::mutex> lock(pool->mutex);
      if (x->state->state != FutureState::Queued) continue;
      x->state->failed = true;
      x->state->message = "The task was cancelled";
      x->state->identifier = internal::visibleId("Eigenkleid:parallel:cancelled");
      x->state->state = FutureState::Finished;
    }
  };
  for (const char* name : {"cancel", "delete"}) {
    const B* old = in.findBuiltin(name);
    const B plain = old ? *old : B();
    const bool isDelete = std::string(name) == "delete";
    def(name, [plain, isDelete](In& in, Values& a, int nargout) -> Values {
      if (a.size() == 1 && as(a[0], static_cast<Future*>(nullptr))) {
        cancelFutures(in, a[0]);
        return {};
      }
      if (isDelete && a.size() == 1 && as(a[0], static_cast<PoolObject<Config>*>(nullptr))) {
        if (in.pool() && as(a[0], static_cast<PoolObject<Config>*>(nullptr))->pool.lock() == in.pool()) in.closePool();
        return {};
      }
      if (isDelete && a.size() == 1 &&
          (as(a[0], static_cast<SharedHandle*>(nullptr)) || as(a[0], static_cast<BoundHandle<Config>*>(nullptr))))
        return {};
      if (!plain) raise("delete: the argument must be a handle object", "Eigenkleid:delete:invalidType");
      return plain(in, a, nargout);
    });
  }
  // ---- data queues and the value store ----
  for (bool pollable : {false, true})
    def(pollable ? "parallel.pool.PollableDataQueue" : "parallel.pool.DataQueue", [pollable](In& in, Values& a, int) {
      nargs(a, 0, 0);
      auto q = std::make_shared<DataQueueObject>();
      in.watch(q);
      q->pollable = pollable;
      return one(Array::object(q));
    });
  static const auto queue = [](const Array& a) {
    auto q = as(a, static_cast<DataQueueObject*>(nullptr));
    if (!q) raise("The first argument must be a data queue", "Eigenkleid:DataQueue:invalidType");
    return q->state;
  };
  def("send", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 2);
    auto q = queue(a[0]);
    if (in.worker())
      in.worker()->pool->sendValue(q, in.exportValue(a[1]));
    else
      in.deliver(q, in.exportValue(a[1]));
    return {};
  });
  def("afterEach", [](In& in, Values& a, int) -> Values {
    nargs(a, 2, 3);
    auto q = queue(a[0]);
    if (!a[1].is(ClassId::FunctionHandle))
      raise("afterEach: a function handle is needed", "Eigenkleid:DataQueue:badCallback");
    q->callbacks.push_back(a[1]);
    std::deque<Array> waiting;
    {
      std::lock_guard<std::mutex> lock(q->mutex);
      waiting.swap(q->items);
    }
    for (const Array& v : waiting) in.callValue(a[1], {in.importValue(v)}, 0);
    return {};
  });
  def("poll", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, 2);
    auto q = queue(a[0]);
    auto ready = [&] {
      std::lock_guard<std::mutex> lock(q->mutex);
      return !q->items.empty();
    };
    if (in.pool() && in.pool()->open()) in.pool()->waitUntil(in, ready, a.size() > 1 ? num(a[1]) : 0);
    std::lock_guard<std::mutex> lock(q->mutex);
    if (q->items.empty()) return {Array(), boolean(false)};
    Array v = q->items.front();
    q->items.pop_front();
    return {in.importValue(v), boolean(true)};
  });
  static const auto store = [](const Array& a) { return as(a, static_cast<ValueStoreObject<Config>*>(nullptr)); };
  static const auto keyList = [](const Array& a) { return cellStrings(a, "Key"); };
  def("getCurrentValueStore", [](In& in, Values& a, int) {
    nargs(a, 0, 0);
    Pool* p = in.worker() ? in.worker()->pool : in.pool().get();
    if (!p) return one(Array());
    auto s = std::make_shared<ValueStoreObject<Config>>();
    s->owner = &in;
    s->state = p->store;
    return one(Array::object(s));
  });
  def("put", [](In& in, Values& a, int) -> Values {
    nargs(a, 3, 3);
    auto s = store(a[0]);
    if (!s) raise("put: the first argument must be a value store", "Eigenkleid:ValueStore:invalidType");
    std::vector<std::string> k = keyList(a[1]);
    std::vector<Array> v =
        a[1].is(ClassId::Cell) && a[2].is(ClassId::Cell) ? a[2].data<Array>() : std::vector<Array>{a[2]};
    if (k.size() != v.size()) raise("put: the number of keys and values must match", "Eigenkleid:ValueStore:count");
    for (Array& x : v) x = in.exportValue(x);
    std::lock_guard<std::mutex> lock(s->state->mutex);
    for (size_t i = 0; i < k.size(); ++i) s->state->values[k[i]] = v[i];
    return {};
  });
  def("get", [](In& in, Values& a, int nargout) {
    auto s = a.empty() ? nullptr : store(a[0]);
    if (!s) return in.callLibrary("el_get", a, nargout);
    nargs(a, 2, 2);
    std::vector<Array> v;
    for (const std::string& k : keyList(a[1])) {
      std::unique_lock<std::mutex> lock(s->state->mutex);
      auto it = s->state->values.find(k);
      if (it == s->state->values.end())
        raise("get: there is no key '" + k + "' in the value store", "Eigenkleid:ValueStore:noKey");
      Array x = it->second;
      lock.unlock();
      v.push_back(in.importValue(x));
    }
    // Also one key gives a cell; store(key) gives the value itself.
    return one(Array::make(ClassId::Cell, a[1].is(ClassId::Cell) ? a[1].dims() : Dims{1, 1}, std::move(v)));
  });
  auto extend = [&](const char* name, B f) {
    const B plain = *in.findBuiltin(name);
    def(name, [plain, f](In& in, Values& a, int nargout) {
      return !a.empty() && store(a[0]) ? f(in, a, nargout) : plain(in, a, nargout);
    });
  };
  extend("keys", [](In&, Values& a, int) {
    auto s = store(a[0]);
    std::lock_guard<std::mutex> lock(s->state->mutex);
    std::vector<std::string> k;
    for (const auto& v : s->state->values) k.push_back(v.first);
    Eigen::Index n = Eigen::Index(k.size());
    return one(cellOfStrings(k, {n, 1}));
  });
  extend("isKey", [](In&, Values& a, int) {
    nargs(a, 2, 2);
    auto s = store(a[0]);
    std::lock_guard<std::mutex> lock(s->state->mutex);
    std::vector<uint8_t> r;
    for (const std::string& k : keyList(a[1])) r.push_back(s->state->values.count(k) > 0);
    return one(Array::make(ClassId::Logical, a[1].is(ClassId::Cell) ? a[1].dims() : Dims{1, 1}, std::move(r)));
  });
  extend("remove", [](In&, Values& a, int) -> Values {
    nargs(a, 2, 2);
    auto s = store(a[0]);
    std::lock_guard<std::mutex> lock(s->state->mutex);
    for (const std::string& k : keyList(a[1])) s->state->values.erase(k);
    return {};
  });
  def("Composite", [](In& in, Values& a, int) {
    nargs(a, 0, 1);
    const int most = in.pool() ? in.pool()->size() : 1;
    const int n = a.empty() ? most : int(count(a[0]));
    if (n > most) raise("Composite: the pool has too few workers", "Eigenkleid:spmd:notEnoughWorkers");
    auto c = std::make_shared<CompositeObject>();
    c->values.resize(size_t(n));
    c->has.resize(size_t(n));
    return one(Array::object(c));
  });
  // ---- inside spmd ----
  for (const char* name : {"spmdIndex", "labindex"})
    def(name, [](In& in, Values& a, int) {
      nargs(a, 0, 0);
      return one(number(in.worker() && in.worker()->group ? in.worker()->groupIndex + 1 : 1));
    });
  for (const char* name : {"spmdSize", "numlabs"})
    def(name, [](In& in, Values& a, int) {
      nargs(a, 0, 0);
      return one(number(in.worker() && in.worker()->group ? in.worker()->group->size : 1));
    });
  static const auto gatherAll = [](In& in, const Array& v) {
    if (!in.worker() || !in.worker()->group) return std::vector<Array>{v};
    std::vector<Array> r = in.worker()->group->gather(in.worker()->groupIndex, in.exportValue(v));
    for (Array& x : r) x = in.importValue(x);
    return r;
  };
  static const auto onlyFor = [](In& in, const Array& v, const Values& a, size_t k) {
    // With a destination, the other workers get [].
    const int me = in.worker() && in.worker()->group ? in.worker()->groupIndex + 1 : 1;
    return a.size() > k && toInt(a[k]) != me ? Array() : v;
  };
  for (const char* name : {"spmdPlus", "gplus"})
    def(name, [](In& in, Values& a, int) {
      nargs(a, 1, 2);
      std::vector<Array> v = gatherAll(in, a[0]);
      Array s = v[0];
      for (size_t k = 1; k < v.size(); ++k) s = in.callLibrary("plus", {s, v[k]}).at(0);
      return one(onlyFor(in, s, a, 1));
    });
  for (const char* name : {"spmdCat", "gcat"})
    def(name, [](In& in, Values& a, int) {
      nargs(a, 1, 3);
      Values v = gatherAll(in, a[0]);
      v.insert(v.begin(), a.size() > 1 ? a[1] : number(2));
      return one(onlyFor(in, in.callLibrary("cat", v).at(0), a, 2));
    });
  for (const char* name : {"spmdBarrier", "labBarrier"})
    def(name, [](In& in, Values& a, int) -> Values {
      nargs(a, 0, 0);
      gatherAll(in, Array());
      return {};
    });
  for (const char* name : {"spmdBroadcast", "labBroadcast"})
    def(name, [](In& in, Values& a, int) {
      nargs(a, 1, 2);
      std::vector<Array> v = gatherAll(in, a.size() > 1 ? a[1] : Array());
      size_t from = size_t(count(a[0]));
      if (from < 1 || from > v.size()) raise("spmdBroadcast: invalid worker number", "Eigenkleid:spmd:badIndex");
      return one(v[from - 1]);
    });
  static const auto peer = [](In& in, const Array& a) {
    if (!in.worker() || !in.worker()->group)
      raise("This function works only inside spmd on a pool", "Eigenkleid:spmd:noPool");
    int k = toInt(a);
    if (k < 1 || k > in.worker()->group->size) raise("Invalid worker number", "Eigenkleid:spmd:badIndex");
    return k - 1;
  };
  for (const char* name : {"spmdSend", "labSend"})
    def(name, [](In& in, Values& a, int) -> Values {
      nargs(a, 2, 3);
      int to = peer(in, a[1]);
      SpmdGroup& g = *in.worker()->group;
      Array v = in.exportValue(a[0]);
      std::lock_guard<std::mutex> lock(g.mutex);
      g.mail[std::make_tuple(in.worker()->groupIndex, to, a.size() > 2 ? toInt(a[2]) : 0)].push_back(v);
      g.changed.notify_all();
      return {};
    });
  for (const char* name : {"spmdReceive", "labReceive"})
    def(name, [](In& in, Values& a, int) {
      nargs(a, 1, 2);
      auto key = std::make_tuple(peer(in, a[0]), in.worker()->groupIndex, a.size() > 1 ? toInt(a[1]) : 0);
      SpmdGroup& g = *in.worker()->group;
      std::unique_lock<std::mutex> lock(g.mutex);
      g.waitFor(lock, std::get<0>(key), [&] { return !g.mail[key].empty(); });
      Array v = g.mail[key].front();
      g.mail[key].pop_front();
      lock.unlock();
      return one(in.importValue(v));
    });
  // ---- other ----
  def("parallel.internal.pool.isPoolWorker", [](In& in, Values& a, int) {
    nargs(a, 0, 0);
    return one(boolean(in.worker() != nullptr));
  });
  def("parallel.Future", [](In&, Values& a, int) {
    nargs(a, 0, 0);
    return one(Array::object(std::make_shared<FutureObject<Config>>()));
  });
  def("pctRunOnAll", [](In& in, Values& a, int) -> Values {
    nargs(a, 1, size_t(-1));
    std::string code;
    for (const Array& x : a) code += (code.empty() ? "" : " ") + text(x, "Code");
    in.evalString(code, 0);
    if (!in.pool()) return {};
    Array f = in.makeHandle("eval");
    std::vector<std::shared_ptr<Future>> v;
    for (int k = 0; k < in.pool()->size(); ++k)
      v.push_back(as(launch(in, f, {Array::chars(code)}, 0, k), static_cast<Future*>(nullptr)));
    waitFor(in, v, std::numeric_limits<double>::infinity(), FutureState::Finished);
    for (const auto& x : v) check(*x->state);
    return {};
  });
  if constexpr (Config::indexBase == 1 && Config::complex && Config::integers && Config::containers &&
                Config::strings && Config::handles && Config::sparse && Config::classdef) {
    in.addScriptFunctions(codistributorClass);
    in.addScriptFunctions(distributedSource().c_str());
  }
}

}  // namespace internal
}  // namespace Eigenkleid

#endif  // Eigenkleid_Parallel_H

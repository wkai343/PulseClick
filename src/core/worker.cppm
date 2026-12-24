module;

#include <QThread>

#include <atomic>
#include <deque>
#include <mutex>

export module pulse.worker;
import pulse.devices;
import pulse.engine;

export namespace pulse {

// One poll loop owns all input descriptors and serializes both buttons' writes.
class Worker final : public QThread {
    Q_OBJECT
public:
    explicit Worker(VirtualMouse &output);
    ~Worker() override;
    auto available() const -> bool { return interrupt >= 0; }
    auto startButton(bool right, Options options) -> void;
    auto setPaused(bool paused) -> void;
    auto stopButton(bool right) -> void;
    auto stopAll() -> void;

signals:
    auto interrupted() -> void;
    auto ready(bool right, int mouseCount) -> void;
    auto sample(bool right, int physical, int generated, qulonglong total) -> void;
    auto stopped(bool right, QString error, QString reason, qulonglong total) -> void;

protected:
    auto run() -> void override;

private:
    enum class Action { Start, Pause, Resume, Stop, StopAll, Quit };
    struct Command {
        Action action;
        bool right = false;
        Options options{};
        Time time = 0;
    };
    auto post(Command command) -> void;
    auto takeCommands() -> std::deque<Command>;

    VirtualMouse &output;
    const int interrupt;
    std::mutex mutex;
    std::deque<Command> commands;
    std::atomic_bool pending{false};
};

} // namespace pulse

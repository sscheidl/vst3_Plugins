#include "syx_file.h"

namespace taureon::herschel {

SyxContent ParseSyx(ByteView file) {
    SyxContent content;
    DumpReceiver receiver;
    SysexStream stream;
    std::string current;

    const auto problem = [&content](const std::string& name, DumpError error) {
        if(content.problems.size() < kMaxProblems)
            content.problems.push_back((name.empty() ? "?" : name) + ": " + ToString(error));
    };

    stream.Feed(file, [&](ByteView message) {
        const DumpMessage parsed = ParseDumpMessage(message);
        if(std::holds_alternative<ForeignMessage>(parsed))
            ++content.foreign_messages;
        const DumpReceiver::Result result = receiver.Feed(message);
        if(result.interrupted)
            problem(current, DumpError::kInterrupted);
        if(const auto* header = std::get_if<DumpHeader>(&parsed))
            current = header->name;
        if(result.event == DumpReceiver::Event::kFailed)
            problem(current, receiver.error());
        if(result.event == DumpReceiver::Event::kComplete
           && content.objects.size() < kMaxObjects)
            content.objects.push_back(receiver.Take());
    });
    if(receiver.active())
        problem(current, DumpError::kIncomplete);
    if(stream.InMessage() || stream.counters().truncated > 0 || stream.counters().oversized > 0)
        problem("File", DumpError::kMalformed);
    return content;
}

} // namespace taureon::herschel

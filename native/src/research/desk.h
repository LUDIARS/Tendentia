// Domain: trend-analysis
#pragma once
// 頼む仕事を 1 つ選び、終わりまで進めて記録する。答えは、検査を通った行だけを使う
#include "analysis/outlook.h"
#include "grok/job_launcher.h"
#include "grok/job_run.h"
#include "research/context_note.h"
#include "research/page_proof.h"
#include "research/plan.h"

#include <lapilli/sqlite.hpp>

#include <cstdint>

namespace tendentia::research {

struct DeskTools {
    grok::GrokJobLauncher* grok = nullptr; // 無ければ、Grok の仕事は頼まない
    ContextWriter* writer = nullptr;       // 無ければ、文は書かない
    PageReader read_page;
    grok::RunEnvironment environment;
    grok::RunLimits limits{};
};

enum class Progress : std::uint8_t {
    Idle,    // 頼むものが無かった
    Worked,  // 1 つ済ませた (失敗も含む)
    Stopped, // サービスが止まる。何も記録しない
};

[[nodiscard]] Progress work_once(lapilli::sqlite::Database& analysis,
                                 const analysis::Outlook* outlook, const DeskTools& tools);

} // namespace tendentia::research

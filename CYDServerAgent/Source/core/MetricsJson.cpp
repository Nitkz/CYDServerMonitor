#include "MetricsJson.h"

#include <iomanip>
#include <sstream>

namespace cyd {
namespace {

std::string EscapeJson(const std::string& s) {
    std::ostringstream oss;
    for (char c : s) {
        switch (c) {
            case '"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b"; break;
            case '\f': oss << "\\f"; break;
            case '\n': oss << "\\n"; break;
            case '\r': oss << "\\r"; break;
            case '\t': oss << "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(static_cast<unsigned char>(c));
                } else {
                    oss << c;
                }
        }
    }
    return oss.str();
}

} // namespace

std::string BuildMetricsJson(const SystemMetrics& m, bool pretty) {
    const char* nl = pretty ? "\n" : "";
    const char* ind1 = pretty ? "  " : "";
    const char* ind2 = pretty ? "    " : "";
    const char* sp = pretty ? " " : "";

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    oss << "{" << nl;
    oss << ind1 << "\"host\":" << sp << "\"" << EscapeJson(m.host) << "\"," << nl;
    oss << ind1 << "\"cpu\":" << sp << m.cpuPercent << "," << nl;
    oss << ind1 << "\"ramUsed\":" << sp << m.ramUsedGB << "," << nl;
    oss << ind1 << "\"ramTotal\":" << sp << m.ramTotalGB << "," << nl;
    oss << ind1 << "\"netRx\":" << sp << m.netRxKBps << "," << nl;
    oss << ind1 << "\"netTx\":" << sp << m.netTxKBps << "," << nl;
    oss << ind1 << "\"diskR\":" << sp << m.diskReadKBps << "," << nl;
    oss << ind1 << "\"diskW\":" << sp << m.diskWriteKBps << "," << nl;
    oss << ind1 << "\"smb\":" << sp << m.smbSessions << "," << nl;
    oss << ind1 << "\"uptime\":" << sp << m.uptimeSec << "," << nl;

    oss << ind1 << "\"vols\":" << sp << "[" << nl;
    for (size_t i = 0; i < m.volumes.size(); ++i) {
        const auto& v = m.volumes[i];
        oss << ind2 << "{" << sp
            << "\"l\":" << sp << "\"" << EscapeJson(v.letter) << "\"," << sp
            << "\"u\":" << sp << v.usedGB << "," << sp
            << "\"t\":" << sp << v.totalGB
            << sp << "}" << (i + 1 < m.volumes.size() ? "," : "") << nl;
    }
    oss << ind1 << "]," << nl;

    oss << ind1 << "\"disks\":" << sp << "[" << nl;
    for (size_t i = 0; i < m.disks.size(); ++i) {
        const auto& d = m.disks[i];
        oss << ind2 << "{" << sp
            << "\"i\":" << sp << d.index << "," << sp
            << "\"m\":" << sp << "\"" << EscapeJson(d.model) << "\"," << sp
            << "\"t\":" << sp << d.tempC << "," << sp
            << "\"h\":" << sp << (d.healthy ? 1 : 0)
            << sp << "}" << (i + 1 < m.disks.size() ? "," : "") << nl;
    }
    oss << ind1 << "]" << nl;
    oss << "}";
    return oss.str();
}

} // namespace cyd

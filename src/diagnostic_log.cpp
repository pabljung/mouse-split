#include "diagnostic_log.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace ms {
namespace {

constexpr std::array<const wchar_t*, button_count> button_names{
    L"esq", L"dir", L"meio", L"x1", L"x2"};

std::wstring describe_frame(MouseFrame frame) {
    std::wstring result;
    if (frame.moved) {
        result = L"movimento ";
    }
    for (unsigned index = 0; index < button_count; ++index) {
        if (frame.down & (1u << index)) {
            result += std::wstring(L"+") + button_names[index] + L" ";
        }
        if (frame.up & (1u << index)) {
            result += std::wstring(L"-") + button_names[index] + L" ";
        }
    }
    if (frame.wheel) {
        result += L"roda " + std::to_wstring(frame.wheel) + L" ";
    }
    if (frame.horizontal_wheel) {
        result += L"roda H " + std::to_wstring(frame.horizontal_wheel);
    }
    return result.empty() ? L"pacote" : result;
}

const wchar_t* kind_name(EventKind kind) {
    switch (kind) {
    case EventKind::started: return L"sessao_inicio";
    case EventKind::packet: return L"raw_input";
    case EventKind::hooks: return L"hook_agregado";
    case EventKind::stopped: return L"sessao_fim";
    case EventKind::error: return L"erro";
    case EventKind::native_position: return L"cursor_nativo";
    case EventKind::step_marker: return L"etapa_manual";
    case EventKind::mapped_position: return L"cursor_mapeado";
    }
    return L"";
}

const wchar_t* disposition_name(Disposition disposition) {
    switch (disposition) {
    case Disposition::observed: return L"observado";
    case Disposition::submitted: return L"enviado";
    case Disposition::discarded: return L"descartado";
    case Disposition::ignored: return L"ignorado";
    }
    return L"";
}

std::string utf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }
    const auto length = static_cast<int>(value.size());
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                         length, nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        throw std::runtime_error("Não foi possível converter o diagnóstico para UTF-8.");
    }
    std::string content(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), length,
                            content.data(), size, nullptr, nullptr) != size) {
        throw std::runtime_error("Não foi possível converter o diagnóstico para UTF-8.");
    }
    return content;
}

std::string csv_text(const std::wstring& value) {
    std::string quoted = "\"";
    for (const char character : utf8(value)) {
        if (character == '"') {
            quoted += '"';
        }
        quoted += character;
    }
    return quoted + "\"";
}

}  // namespace

void DiagnosticLog::add(RunEvent event) {
    if (event.time_ms == 0) {
        event.time_ms = GetTickCount64();
    }
    const std::lock_guard<std::mutex> lock(mutex_);
    events_[next_ % capacity] = std::move(event);
    ++next_;
}

TraceSnapshot DiagnosticLog::read(std::uint64_t from) {
    const std::lock_guard<std::mutex> lock(mutex_);
    const auto oldest = next_ > capacity ? next_ - capacity : 0;
    TraceSnapshot result{(std::max)(oldest, from), next_, {}};
    if (result.first >= result.next) {
        return result;
    }
    result.events.reserve(static_cast<std::size_t>(result.next - result.first));
    for (auto sequence = result.first; sequence < result.next; ++sequence) {
        result.events.push_back(events_[sequence % capacity]);
    }
    return result;
}

std::wstring describe_event(const RunEvent& event) {
    if (event.kind == EventKind::packet) {
        const auto source = event.device == no_device ? L"Origem desconhecida"
                                                      : L"Mouse " + std::to_wstring(event.device + 1);
        const auto detail = event.message.empty() ? L"" : L" · " + event.message;
        auto frame = event.frame;
        frame.moved = event.raw_movement || frame.moved;
        return source + L" · " + describe_frame(frame) + L" · " +
               disposition_name(event.disposition) + detail;
    }
    if (event.kind == EventKind::native_position) {
        return L"Cursor nativo · " + std::to_wstring(event.position.x) + L", " +
               std::to_wstring(event.position.y);
    }
    return event.message.empty() ? kind_name(event.kind) : event.message;
}

void export_diagnostic_csv(const std::filesystem::path& path, const TraceSnapshot& snapshot) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output << "\xef\xbb\xbf"
              "sequencia,tempo_ms,tipo,mouse,x,y,movimento_raw,cursor_moveu,botoes_press,botoes_soltos,"
              "roda_v,roda_h,decisao,enviados,hook_bloqueados,hook_movimento,hook_botoes,hook_roda,"
              "hook_eco,hook_externo,descricao,overlay_envios,overlay_media_ms,overlay_pico_ms\r\n";
    if (snapshot.first != 0) {
        output << "0,0,retencao" << std::string(18, ',')
               << csv_text(L"Eventos anteriores substituídos pelo limite do log: " +
                           std::to_wstring(snapshot.first)) << ",,,\r\n";
    }
    auto sequence = snapshot.first;
    for (const auto& event : snapshot.events) {
        output << ++sequence << ',' << event.time_ms << ',' << utf8(kind_name(event.kind)) << ',';
        if (event.device != no_device) {
            output << event.device + 1;
        }
        output << ',';
        if (event.device != no_device || event.kind == EventKind::native_position) {
            output << event.position.x << ',' << event.position.y;
        } else {
            output << ',';
        }
        output << ',' << event.raw_movement << ',' << event.frame.moved << ','
               << event.frame.down << ',' << event.frame.up
               << ',' << event.frame.wheel << ',' << event.frame.horizontal_wheel
               << ',' << utf8(disposition_name(event.disposition)) << ',' << event.submitted
               << ',' << event.blocked << ',' << event.blocked_movement << ',' << event.blocked_button
               << ',' << event.blocked_wheel << ',' << event.acknowledged << ',' << event.foreign
               << ',' << csv_text(describe_event(event)) << ',' << event.visual_submissions
               << ',' << event.mean_overlay_ms << ',' << event.peak_overlay_ms << "\r\n";
    }
    output.close();
}

}  // namespace ms

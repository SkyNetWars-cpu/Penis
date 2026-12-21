#include "DialogueSystem.h"
#include <cstdio>
#include <cstring>

namespace ac {

static void copyStr(char* dst, size_t n, const char* src) {
    if (!src || n == 0) { if (n > 0) dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < n && src[i] != '\0') { dst[i] = src[i]; ++i; }
    dst[i] = '\0';
}

static const char* speakerTitle(DialogueSpeaker spk) {
    switch (spk) {
        case SPK_DISPATCH:  return "ДИСПЕТЧЕР";
        case SPK_TAXI:      return "АВТО-ТАКСИ";
        case SPK_PASSENGER: return "ПАССАЖИР";
        default:            return "";
    }
}

void DialogueSystem::reset() {
    std::memset(&current, 0, sizeof(current));
    std::memset(&pendingSpeech, 0, sizeof(pendingSpeech));
    std::memset(queue_, 0, sizeof(queue_));
    queueHead_ = 0;
    queueCount_ = 0;
    chatCooldown_ = 14.0f;
}

void DialogueSystem::clearPendingSpeech() {
    pendingSpeech.pending = false;
}

void DialogueSystem::enqueueOrShow(const DialogueLine& line) {
    if (!current.active) {
        current = line;
        pendingSpeech.pending = true;
        pendingSpeech.speaker = line.speaker;
        pendingSpeech.voicePitch = line.voicePitch;
        pendingSpeech.isRadio = line.isRadio;
        copyStr(pendingSpeech.clipId, sizeof(pendingSpeech.clipId), line.clipId);
        copyStr(pendingSpeech.text, sizeof(pendingSpeech.text), line.text);
        return;
    }
    if (queueCount_ < 3) {
        int slot = (queueHead_ + queueCount_) % 3;
        queue_[slot] = line;
        queueCount_++;
    }
}

void DialogueSystem::say(DialogueSpeaker spk, const char* clipId, const char* text,
                         float duration, uint8_t voicePitch, bool isRadio) {
    DialogueLine line{};
    line.active = true;
    line.speaker = spk;
    copyStr(line.speakerLabel, sizeof(line.speakerLabel), speakerTitle(spk));
    copyStr(line.clipId, sizeof(line.clipId), clipId);
    copyStr(line.text, sizeof(line.text), text);
    line.ttl = duration;
    line.maxTtl = duration;
    line.voicePitch = voicePitch;
    line.isRadio = isRadio;
    enqueueOrShow(line);
}

void DialogueSystem::update(float dt) {
    if (chatCooldown_ > 0.0f) chatCooldown_ -= dt;
    if (current.active) {
        current.ttl -= dt;
        if (current.ttl <= 0.0f) {
            current.active = false;
            if (queueCount_ > 0) {
                DialogueLine next = queue_[queueHead_];
                queueHead_ = (queueHead_ + 1) % 3;
                queueCount_--;
                current = next;
                pendingSpeech.pending = true;
                pendingSpeech.speaker = next.speaker;
                pendingSpeech.voicePitch = next.voicePitch;
                pendingSpeech.isRadio = next.isRadio;
                copyStr(pendingSpeech.clipId, sizeof(pendingSpeech.clipId), next.clipId);
                copyStr(pendingSpeech.text, sizeof(pendingSpeech.text), next.text);
            }
        }
    }
}

void DialogueSystem::onShiftStart() {
    say(SPK_DISPATCH, "shift_start", "Борт один, выход на линию. Город спокойный, ждите первый заказ.", 4.6f, 2, true);
}

void DialogueSystem::onNewOrder(const PassengerOrder& order, const char* pickupName, FastRng& rng) {
    (void)rng;
    char buf[128];
    std::snprintf(buf, sizeof(buf), "Борт один, новый заказ. %s ждёт у %s.", order.name, pickupName ? pickupName : "остановки");
    say(SPK_DISPATCH, "order_new", buf, 4.4f, 2, true);
    say(SPK_TAXI, "taxi_accept", "Принято. Прокладываю безопасный маршрут к точке посадки.", 3.6f, 1, true);
}

void DialogueSystem::onBoarding(const PassengerOrder& order, const char* destName, FastRng& rng) {
    (void)destName;
    uint8_t vp = (order.type == PT_TOURIST || order.type == PT_FAMILY || order.type == PT_NERVOUS) ? 2 : 0;
    const char* clip = "pax_board_gen";
    const char* txt = "Добрый день. Поехали по адресу, не спешите.";
    switch (order.type) {
        case PT_LATE:    clip = "pax_board_late";    txt = "Здравствуйте! Я очень опаздываю, можно побыстрее?"; break;
        case PT_WEALTHY: clip = "pax_board_wealthy"; txt = "Добрый вечер. Плавный ход, без резких торможений."; break;
        case PT_TOURIST: clip = "pax_board_tour";    txt = "Привет! Покажете красивый город по дороге?"; break;
        case PT_NIGHT:   clip = "pax_board_night";   txt = "Ночной город сегодня красивый. Погнали домой."; break;
        case PT_LUGGAGE: clip = "pax_board_luggage"; txt = "У меня тяжёлый чемодан, спасибо что подождали."; break;
        case PT_FAMILY:  clip = "pax_board_family";  txt = "Осторожнее на поворотах, мы с ребёнком."; break;
        case PT_FRIENDS: clip = "pax_board_friends"; txt = "Нас целая компания! Довезёшь до клуба?"; break;
        case PT_NERVOUS: clip = "pax_board_nervous"; txt = "Ой, только аккуратно, я боюсь быстрой езды."; break;
        case PT_HURRIED: clip = "pax_board_hurry";   txt = "Срочная встреча! Зелёная волна не помешает."; break;
        default:
            if (rng.next01() > 0.5f) { clip = "pax_board_alt"; txt = "Салют! Надеюсь, без пробок сегодня."; }
            break;
    }
    say(SPK_PASSENGER, clip, txt, 4.2f, vp, false);
    chatCooldown_ = 16.0f;
}

void DialogueSystem::onHardBrake(const PassengerOrder& order, FastRng& rng) {
    (void)rng;
    uint8_t vp = (order.type == PT_NERVOUS || order.type == PT_FAMILY) ? 2 : 0;
    if (order.type == PT_NERVOUS || order.type == PT_FAMILY) {
        say(SPK_PASSENGER, "pax_brake_scared", "Осторожнее! Зачем так резко тормозить?", 3.6f, vp, false);
    } else {
        say(SPK_PASSENGER, "pax_brake_mild", "Эй, помягче с тормозами!", 3.2f, vp, false);
    }
}

void DialogueSystem::onMidRideChat(const PassengerOrder& order, bool isRaining, bool isNight, bool inTraffic, FastRng& rng) {
    if (chatCooldown_ > 0.0f || current.active) return;
    uint8_t vp = (order.type == PT_TOURIST || order.type == PT_FAMILY || order.type == PT_NERVOUS) ? 2 : 0;
    if (inTraffic) {
        say(SPK_PASSENGER, "pax_traffic", "Опять пробка на этом перекрёстке... Ну хоть едем плавно.", 4.0f, vp, false);
    } else if (isRaining) {
        say(SPK_PASSENGER, "pax_rain", "Какой дождь сегодня! Хорошо, что в салоне сухо и тепло.", 4.0f, vp, false);
    } else if (isNight) {
        say(SPK_PASSENGER, "pax_night", "Люблю ночные улицы и огни на мокрых дорогах.", 4.0f, vp, false);
    } else if (order.type == PT_TOURIST) {
        say(SPK_PASSENGER, "pax_tour_chat", "Ух ты, какое высокое здание слева! Отличный район.", 4.0f, 2, false);
    } else if (rng.next01() < 0.5f) {
        say(SPK_PASSENGER, "pax_calm_chat", "Удобная у вас машина. Автопилот едет лучше людей.", 3.8f, vp, false);
    } else {
        say(SPK_DISPATCH, "disp_check", "Борт один, движение по графику. На линии всё спокойно.", 3.8f, 2, true);
    }
    chatCooldown_ = 22.0f + rng.range(0.0f, 10.0f);
}

void DialogueSystem::onTripComplete(const PassengerOrder& order, int tip, FastRng& rng) {
    (void)rng;
    uint8_t vp = (order.type == PT_TOURIST || order.type == PT_FAMILY || order.type == PT_NERVOUS) ? 2 : 0;
    if (tip >= 40) {
        say(SPK_PASSENGER, "pax_bye_tip", "Спасибо за отличную поездку! Оставьте чаевые себе.", 3.8f, vp, false);
    } else {
        say(SPK_PASSENGER, "pax_bye", "Спасибо, доехали быстро. Хорошей смены!", 3.6f, vp, false);
    }
    say(SPK_DISPATCH, "disp_clear", "Заказ закрыт, оплата прошла. Борт свободен.", 3.5f, 2, true);
}

void DialogueSystem::onOrderCancelled() {
    say(SPK_DISPATCH, "disp_cancel", "Клиент отменил заказ. Возвращайтесь в режим поиска.", 3.8f, 2, true);
}

void DialogueSystem::onReroute(const char* reason) {
    (void)reason;
    say(SPK_DISPATCH, "disp_reroute", "Внимание, впереди перекрытие дороги. Смените маршрут.", 4.0f, 2, true);
    say(SPK_TAXI, "taxi_reroute", "Понял, перестраиваю путь в объезд затора.", 3.4f, 1, true);
}

void DialogueSystem::onLowFuel() {
    say(SPK_DISPATCH, "disp_fuel", "Борт один, низкий заряд топлива. Направляйтесь на АЗС.", 4.0f, 2, true);
}

void DialogueSystem::onNeedService() {
    say(SPK_DISPATCH, "disp_service", "Требуется техосмотр. Следуйте на станцию сервиса.", 4.0f, 2, true);
}

void DialogueSystem::onRefueled() {
    say(SPK_TAXI, "taxi_refueled", "Бак полный. Готов принимать новые заказы.", 3.4f, 1, true);
}

void DialogueSystem::onServiced() {
    say(SPK_TAXI, "taxi_serviced", "Техническое обслуживание завершено. Машина исправна.", 3.5f, 1, true);
}

void DialogueSystem::onWeather(WeatherType w) {
    if (w == W_STORM) say(SPK_DISPATCH, "disp_storm", "Штормовое предупреждение! Сбавьте скорость на мостах.", 4.2f, 2, true);
    else if (w == W_RAIN || w == W_HEAVY_RAIN) say(SPK_DISPATCH, "disp_rain", "Начался дождь, дорога скользкая. Соблюдайте дистанцию.", 4.0f, 2, true);
    else if (w == W_FOG) say(SPK_DISPATCH, "disp_fog", "Плотный туман в низине, включите фары.", 3.8f, 2, true);
}

void DialogueSystem::onEventAlert(EventKind kind) {
    switch (kind) {
        case EV_ACCIDENT:   say(SPK_DISPATCH, "ev_crash", "Внимание, ДТП на проспекте! Полоса временно перекрыта.", 4.4f, 2, true); break;
        case EV_ROADWORKS:  say(SPK_DISPATCH, "ev_works", "Дорожные работы впереди, возможны задержки.", 4.0f, 2, true); break;
        case EV_AMBULANCE:  say(SPK_DISPATCH, "ev_amb",   "Уступите дорогу скорой помощи с сиреной.", 4.0f, 2, true); break;
        case EV_FIRE:       say(SPK_DISPATCH, "ev_fire",  "Вызов пожарной службы, соблюдайте осторожность.", 4.0f, 2, true); break;
        case EV_POLICE_STOP:say(SPK_DISPATCH, "ev_pol",   "Работает патруль полиции, сбавьте ход.", 3.8f, 2, true); break;
        default:            say(SPK_DISPATCH, "ev_break", "На обочине неисправный автомобиль, объезжайте.", 3.8f, 2, true); break;
    }
}

} // namespace ac

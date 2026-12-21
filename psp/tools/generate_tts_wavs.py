#!/usr/bin/env python3
"""
Pre-renders normalized Russian voice clips (WAV 22050Hz mono 16-bit PCM)
for AUTONOMOUS CITY: STREET LIFE on Sony PSP.

Primary provider: edge-tts (ru-RU-SvetlanaNeural / ru-RU-DmitryNeural)
Fallback provider: gTTS (Russian) if Edge TTS closes connection (e.g. WS 1006)
Resumable: skips valid existing WAV files.

Usage:
  python3 psp/tools/generate_tts_wavs.py [--best-effort]
"""
import argparse
import asyncio
import os
import subprocess
import sys

LINES = {
    "shift_start":       ("ru-RU-SvetlanaNeural", "Борт один, выход на линию. Город спокойный, ждите первый заказ."),
    "order_new":         ("ru-RU-SvetlanaNeural", "Борт один, новый заказ. Пассажир ждёт у остановки."),
    "taxi_accept":       ("ru-RU-DmitryNeural",   "Принято. Прокладываю безопасный маршрут к точке посадки."),
    "pax_board_gen":     ("ru-RU-DmitryNeural",   "Добрый день. Поехали по адресу, не спешите."),
    "pax_board_alt":     ("ru-RU-DmitryNeural",   "Салют! Надеюсь, без пробок сегодня."),
    "pax_board_late":    ("ru-RU-DmitryNeural",   "Здравствуйте! Я очень опаздываю, можно побыстрее?"),
    "pax_board_wealthy": ("ru-RU-DmitryNeural",   "Добрый вечер. Плавный ход, без резких торможений."),
    "pax_board_tour":    ("ru-RU-SvetlanaNeural", "Привет! Покажете красивый город по дороге?"),
    "pax_board_night":   ("ru-RU-DmitryNeural",   "Ночной город сегодня красивый. Погнали домой."),
    "pax_board_luggage": ("ru-RU-DmitryNeural",   "У меня тяжёлый чемодан, спасибо что подождали."),
    "pax_board_family":  ("ru-RU-SvetlanaNeural", "Осторожнее на поворотах, мы с ребёнком."),
    "pax_board_friends": ("ru-RU-DmitryNeural",   "Нас целая компания! Довезёшь до клуба?"),
    "pax_board_nervous": ("ru-RU-SvetlanaNeural", "Ой, только аккуратно, я боюсь быстрой езды."),
    "pax_board_hurry":   ("ru-RU-DmitryNeural",   "Срочная встреча! Зелёная волна не помешает."),
    "pax_brake_scared":  ("ru-RU-SvetlanaNeural", "Осторожнее! Зачем так резко тормозить?"),
    "pax_brake_mild":    ("ru-RU-DmitryNeural",   "Эй, помягче с тормозами!"),
    "pax_traffic":       ("ru-RU-DmitryNeural",   "Опять пробка на этом перекрёстке. Ну хоть едем плавно."),
    "pax_rain":          ("ru-RU-SvetlanaNeural", "Какой дождь сегодня! Хорошо, что в салоне сухо и тепло."),
    "pax_night":         ("ru-RU-SvetlanaNeural", "Люблю ночные улицы и огни на мокрых дорогах."),
    "pax_tour_chat":     ("ru-RU-SvetlanaNeural", "Ух ты, какое высокое здание слева! Отличный район."),
    "pax_calm_chat":     ("ru-RU-DmitryNeural",   "Удобная у вас машина. Автопилот едет лучше людей."),
    "disp_check":        ("ru-RU-SvetlanaNeural", "Борт один, движение по графику. На линии всё спокойно."),
    "pax_bye_tip":       ("ru-RU-DmitryNeural",   "Спасибо за отличную поездку! Оставьте чаевые себе."),
    "pax_bye":           ("ru-RU-DmitryNeural",   "Спасибо, доехали быстро. Хорошей смены!"),
    "disp_clear":        ("ru-RU-SvetlanaNeural", "Заказ закрыт, оплата прошла. Борт свободен."),
    "disp_cancel":       ("ru-RU-SvetlanaNeural", "Клиент отменил заказ. Возвращайтесь в режим поиска."),
    "disp_reroute":      ("ru-RU-SvetlanaNeural", "Внимание, впереди перекрытие дороги. Смените маршрут."),
    "taxi_reroute":      ("ru-RU-DmitryNeural",   "Понял, перестраиваю путь в объезд затора."),
    "disp_fuel":         ("ru-RU-SvetlanaNeural", "Борт один, низкий заряд топлива. Направляйтесь на АЗС."),
    "disp_service":      ("ru-RU-SvetlanaNeural", "Требуется техосмотр. Следуйте на станцию сервиса."),
    "taxi_refueled":     ("ru-RU-DmitryNeural",   "Бак полный. Готов принимать новые заказы."),
    "taxi_serviced":     ("ru-RU-DmitryNeural",   "Техническое обслуживание завершено. Машина исправна."),
    "disp_storm":        ("ru-RU-SvetlanaNeural", "Штормовое предупреждение! Сбавьте скорость на мостах."),
    "disp_rain":         ("ru-RU-SvetlanaNeural", "Начался дождь, дорога скользкая. Соблюдайте дистанцию."),
    "disp_fog":          ("ru-RU-SvetlanaNeural", "Плотный туман в низине, включите фары."),
    "ev_crash":          ("ru-RU-SvetlanaNeural", "Внимание, ДТП на проспекте! Полоса временно перекрыта."),
    "ev_works":          ("ru-RU-SvetlanaNeural", "Дорожные работы впереди, возможны задержки."),
    "ev_amb":            ("ru-RU-SvetlanaNeural", "Уступите дорогу скорой помощи с сиреной."),
    "ev_fire":           ("ru-RU-SvetlanaNeural", "Вызов пожарной службы, соблюдайте осторожность."),
    "ev_pol":            ("ru-RU-SvetlanaNeural", "Работает патруль полиции, сбавьте ход."),
    "ev_break":          ("ru-RU-SvetlanaNeural", "На обочине неисправный автомобиль, объезжайте."),
}


def convert_to_psp_wav(mp3_path: str, wav_path: str) -> None:
    subprocess.run(
        [
            "ffmpeg", "-y", "-i", mp3_path,
            "-af", "loudnorm=I=-16:TP=-1.5:LRA=9",
            "-ar", "22050", "-ac", "1", "-c:a", "pcm_s16le",
            wav_path,
        ],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )


def try_gtts(text: str, mp3_path: str, wav_path: str) -> bool:
    try:
        from gtts import gTTS
        gTTS(text=text, lang="ru").save(mp3_path)
        convert_to_psp_wav(mp3_path, wav_path)
        return os.path.exists(wav_path) and os.path.getsize(wav_path) > 1000
    except Exception as e:
        print(f"  [gTTS fallback error] {e}")
        return False


async def generate_one(edge_tts, out_dir: str, clip_id: str, voice: str, text: str) -> bool:
    mp3 = os.path.join(out_dir, f"{clip_id}.mp3")
    wav = os.path.join(out_dir, f"{clip_id}.wav")

    # Skip valid cached clips so retries/CI cache resume cleanly
    if os.path.exists(wav) and os.path.getsize(wav) > 1000:
        print(f"[SKIP] {clip_id}.wav (cached)")
        return True

    # 1. Try Edge TTS sequentially with exponential backoff (avoids WS 1006 burst throttling)
    if edge_tts is not None:
        delays = [1.5, 3.0, 5.0, 8.0]
        for attempt, delay in enumerate(delays, start=1):
            try:
                comm = edge_tts.Communicate(text, voice)
                await comm.save(mp3)
                if os.path.exists(mp3) and os.path.getsize(mp3) > 500:
                    convert_to_psp_wav(mp3, wav)
                    print(f"[OK edge-tts] {clip_id}.wav")
                    return True
            except Exception as e:
                print(f"  [edge-tts retry {attempt}/{len(delays)}] {clip_id}: {e}")
            finally:
                if os.path.exists(mp3):
                    os.remove(mp3)
            await asyncio.sleep(delay)

    # 2. Secondary fallback: gTTS Russian if Edge TTS blocked/dropped (WS 1006)
    try:
        if try_gtts(text, mp3, wav):
            print(f"[OK gTTS] {clip_id}.wav")
            return True
    finally:
        if os.path.exists(mp3):
            os.remove(mp3)

    print(f"[WARN] Failed to synthesize {clip_id}.wav")
    return False


async def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--best-effort", action="store_true", help="Do not fail exit code if some clips fail")
    args = parser.parse_args()

    try:
        import edge_tts
    except ImportError:
        edge_tts = None
        print("[WARN] edge-tts not installed; trying gTTS fallback only")

    out_dir = os.path.join(os.path.dirname(__file__), "..", "voice")
    os.makedirs(out_dir, exist_ok=True)

    ok_count = 0
    failed = []
    # Sequential + polite spacing prevents Microsoft Edge TTS WS 1006 rate-limit disconnects
    for clip_id, (voice, text) in LINES.items():
        if await generate_one(edge_tts, out_dir, clip_id, voice, text):
            ok_count += 1
        else:
            failed.append(clip_id)
        await asyncio.sleep(0.55)

    print(f"Summary: {ok_count}/{len(LINES)} WAV clips ready in {out_dir}")
    if failed:
        print(f"Missing clips ({len(failed)}): {', '.join(failed)}")
        if not args.best_effort:
            sys.exit(1)


if __name__ == "__main__":
    asyncio.run(main())

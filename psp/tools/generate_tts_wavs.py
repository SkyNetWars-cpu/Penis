#!/usr/bin/env python3
"""
Pre-renders studio neural Russian TTS voice clips (WAV 22050Hz mono 16-bit PCM)
for AUTONOMOUS CITY: STREET LIFE on Sony PSP.

Automatically executed in GitHub Actions (.github/workflows/build-psp.yml).
Drop the generated `voice/` folder next to `EBOOT.PBP` (`ms0:/PSP/GAME/AutonomousCity/voice/`).

Requires:
  pip install edge-tts
  ffmpeg in PATH
"""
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


async def generate_one(sem, edge_tts, out_dir, clip_id, voice, text):
    mp3 = os.path.join(out_dir, f"{clip_id}.mp3")
    wav = os.path.join(out_dir, f"{clip_id}.wav")
    async with sem:
        last_err = None
        for attempt in range(1, 4):
            try:
                comm = edge_tts.Communicate(text, voice)
                await comm.save(mp3)
                # Normalize volume slightly and convert to clean 22050Hz mono PCM16 WAV for PSP
                subprocess.run(
                    [
                        "ffmpeg", "-y", "-i", mp3,
                        "-af", "loudnorm=I=-16:TP=-1.5:LRA=9",
                        "-ar", "22050", "-ac", "1", "-c:a", "pcm_s16le", wav
                    ],
                    check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
                )
                if os.path.exists(mp3):
                    os.remove(mp3)
                print(f"[OK] {clip_id}.wav")
                return
            except Exception as e:
                last_err = e
                await asyncio.sleep(1.2 * attempt)
        if os.path.exists(mp3):
            os.remove(mp3)
        raise RuntimeError(f"Failed to generate {clip_id}: {last_err}")


async def main():
    try:
        import edge_tts
    except ImportError:
        print("Install edge-tts first: pip install edge-tts")
        sys.exit(1)

    out_dir = os.path.join(os.path.dirname(__file__), "..", "voice")
    os.makedirs(out_dir, exist_ok=True)
    sem = asyncio.Semaphore(4)
    tasks = [
        generate_one(sem, edge_tts, out_dir, clip_id, voice, text)
        for clip_id, (voice, text) in LINES.items()
    ]
    await asyncio.gather(*tasks)
    print(f"Done! {len(LINES)} normalized neural WAV clips written to {out_dir}")


if __name__ == "__main__":
    asyncio.run(main())

import argparse
import csv
from collections import defaultdict
from pathlib import Path

import matplotlib.pyplot as plt


def load_results(csv_path):
    required_columns = {"clients", "throughput_msg_per_sec", "success"}
    grouped = defaultdict(list)

    try:
        with csv_path.open("r", newline="", encoding="utf-8-sig") as file:
            reader = csv.DictReader(file)
            if not reader.fieldnames or not required_columns.issubset(reader.fieldnames):
                missing = required_columns - set(reader.fieldnames or [])
                raise ValueError(
                    "В CSV отсутствуют обязательные столбцы: "
                    + ", ".join(sorted(missing))
                )

            for row_number, row in enumerate(reader, start=2):
                try:
                    clients = int(row["clients"])
                    throughput = float(row["throughput_msg_per_sec"])
                    success = int(row["success"])
                except (TypeError, ValueError) as error:
                    raise ValueError(
                        f"Некорректные данные в строке {row_number}: {error}"
                    ) from error

                if success == 1:
                    if clients <= 0 or throughput < 0:
                        raise ValueError(
                            f"Некорректные значения clients или throughput "
                            f"в строке {row_number}"
                        )
                    grouped[clients].append(throughput)

    except FileNotFoundError as error:
        raise FileNotFoundError(
            f"Не найден CSV-файл: {csv_path}\n"
            "Укажи путь через параметр --input."
        ) from error

    if not grouped:
        raise ValueError("В CSV нет успешных испытаний для построения графика.")

    return grouped


def main():
    project_root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(
        description="Построение графика средней пропускной способности TCP-чата."
    )
    parser.add_argument(
        "--input",
        type=Path,
        default=project_root / "data" / "benchmark_results.csv",
        help="Путь к benchmark_results.csv.",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=project_root / "results" / "average_throughput.png",
        help="Путь для сохранения PNG-графика.",
    )
    args = parser.parse_args()

    grouped = load_results(args.input)
    client_counts = sorted(grouped)
    averages = [
        sum(grouped[count]) / len(grouped[count])
        for count in client_counts
    ]

    plt.figure(figsize=(8, 5))
    bars = plt.bar(
        [str(count) for count in client_counts],
        averages,
    )
    plt.title("Средняя пропускная способность TCP-чата")
    plt.xlabel("Количество клиентов")
    plt.ylabel("Сообщений в секунду")
    plt.grid(axis="y", alpha=0.3)

    for bar, average in zip(bars, averages):
        plt.annotate(
            f"{average:.2f}",
            (bar.get_x() + bar.get_width() / 2, bar.get_height()),
            xytext=(0, 5),
            textcoords="offset points",
            ha="center",
        )

    plt.tight_layout()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    plt.savefig(args.output, dpi=160)
    plt.close()

    print("Средняя пропускная способность по успешным испытаниям:")
    for count, average in zip(client_counts, averages):
        print(f"{count} клиентов: {average:.3f} сообщ./с ({len(grouped[count])} запусков)")
    print(f"График сохранён: {args.output.resolve()}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(f"Ошибка: {error}")

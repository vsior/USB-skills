#!/usr/bin/env bash
# Проверка всех скиллов в репозитории AI-USB-skills:
#  - наличие skills/<name>/SKILL.md
#  - YAML frontmatter с полями name и description
#  - name == имя каталога скилла
#  - отсутствие пустых/битых относительных ссылок на references/ внутри SKILL.md
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SKILLS_DIR="$ROOT/skills"
errors=0

if [ ! -d "$SKILLS_DIR" ]; then
    echo "ERROR: нет каталога skills/ в $ROOT" >&2
    exit 1
fi

for skill_dir in "$SKILLS_DIR"/*/; do
    [ -d "$skill_dir" ] || continue
    skill_dir="${skill_dir%/}"
    skill_name="$(basename "$skill_dir")"
    skill_file="$skill_dir/SKILL.md"

    if [ ! -f "$skill_file" ]; then
        echo "ERROR: $skill_name: отсутствует SKILL.md"
        errors=$((errors + 1))
        continue
    fi

    # Извлекаем frontmatter между первой и второй строками '---'
    fm="$(awk 'NR==1 && $0=="---" {in_fm=1; next} in_fm && $0=="---" {exit} in_fm {print}' "$skill_file")"

    if [ -z "$fm" ]; then
        echo "ERROR: $skill_name: отсутствует YAML frontmatter"
        errors=$((errors + 1))
        continue
    fi

    name="$(printf '%s\n' "$fm" | sed -n 's/^name:[[:space:]]*//p' | head -n 1 | tr -d '"'"'"' ')"
    desc="$(printf '%s\n' "$fm" | sed -n 's/^description:[[:space:]]*//p' | head -n 1)"

    if [ -z "$name" ]; then
        echo "ERROR: $skill_name: нет поля name во frontmatter"
        errors=$((errors + 1))
    elif [ "$name" != "$skill_name" ]; then
        echo "ERROR: $skill_name: name='$name' не совпадает с именем каталога"
        errors=$((errors + 1))
    fi

    if [ -z "$desc" ]; then
        echo "ERROR: $skill_name: нет поля description во frontmatter"
        errors=$((errors + 1))
    fi

    if printf '%s' "$desc" | grep -qv '^Use when'; then
        echo "WARN: $skill_name: description не начинается с 'Use when'"
    fi

    # Проверяем ссылки вида ](references/...)
    while IFS= read -r ref; do
        [ -n "$ref" ] || continue
        if [ ! -e "$skill_dir/$ref" ]; then
            echo "ERROR: $skill_name: битая ссылка на '$ref' в SKILL.md"
            errors=$((errors + 1))
        fi
    done <<EOF
$(grep -oE '\]\((references/[^)#]+)' "$skill_file" | sed -E 's/^\]\(//' | sort -u || true)
EOF

    if [ "$errors" -eq 0 ]; then
        echo "OK: $skill_name"
    fi
done

if [ "$errors" -ne 0 ]; then
    echo "FAIL: найдено ошибок: $errors" >&2
    exit 1
fi

echo "Все скиллы валидны."

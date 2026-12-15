#!/system/bin/sh
set -eu
state=$1
previous=
have_previous=0
pulse_until=0

while :; do
    now=$(cut -d. -f1 /proc/uptime)
    keys=$(cmd notification list 2>/dev/null) && {
        keys=$(printf '%s\n' "$keys" | awk -F '|' '$1 ~ /^-?[0-9]+$/ && NF >= 5' | sort -u)
        if [ "$have_previous" = 1 ] && [ "$keys" != "$previous" ]; then
            added=$(printf '%s\n' "$previous" '@@' "$keys" | awk '
                $0 == "@@" { after = 1; next }
                !after { seen[$0] = 1; next }
                length($0) && !seen[$0] { print 1; exit }
            ')
            [ "$added" != 1 ] || pulse_until=$((now + 4))
        fi
        previous=$keys
        have_previous=1
    }

    battery=$(dumpsys -t 1 battery 2>/dev/null | awk '
        /present: true/ {present=1}
        /(AC|USB|Wireless|Dock) powered: true/ {power=1}
        /^[[:space:]]*status: [25]$/ {charging=1}
        /^[[:space:]]*level: [0-9]+$/ {level=$2}
        END { if (present && (power || charging) && level >= 0 && level <= 100 && level != "") print level }
    ')
    foreground=$(dumpsys -t 1 activity activities 2>/dev/null | awk '
        /topResumedActivity|mResumedActivity/ && /com[.]google[.]android[.]apps[.]bard\// { print 1; exit }
    ')

    mode=idle
    level=0
    if [ "$now" -lt "$pulse_until" ]; then
        mode=notification
    elif [ "$foreground" = 1 ]; then
        mode=gemini
    elif [ -n "$battery" ]; then
        mode=charging
        level=$battery
    fi
    printf '%s %s\n' "$mode" "$level" >"$state.next"
    mv -f "$state.next" "$state"
    sleep 2
done

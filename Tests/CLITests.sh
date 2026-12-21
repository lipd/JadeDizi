#!/bin/sh
# Run the two documented entry points on the same performance, in a path with spaces.
set -eu
build=${1:-Build}
tmp=$(mktemp -d "$build/cli test.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
renderer="$build/jade-render"
tone="$tmp/tone-00"
"$build/test-tones" "$tmp"
"$renderer" "$tone.mid" "$tmp/replay.wav"
cmp "$tone.wav" "$tmp/replay.wav"
"$renderer" "$tone.mid" "$tmp/wind.wav" --param 5=1
if cmp -s "$tone.wav" "$tmp/wind.wav"; then
    echo 'The test wind fader did not respond.' >&2
    exit 1
fi
"$renderer" "$tone.mid" "$tmp/hall.wav" --stage hall
if cmp -s "$tone.wav" "$tmp/hall.wav"; then
    echo 'Hall render unexpectedly identical to the dry tone.' >&2
    exit 1
fi

# The named pipe overrides the embedded body without transposing the MIDI.
"$renderer" "$tone.mid" "$tmp/named.wav" --pipe Eb5
"$renderer" "$tone.mid" "$tmp/params.wav" --param 0=0 --param 18=8
cmp "$tmp/named.wav" "$tmp/params.wav"
"$renderer" "$tone.mid" "$tmp/alias.wav" --pipe 'D#5'
cmp "$tmp/named.wav" "$tmp/alias.wav"
if cmp -s "$tone.wav" "$tmp/named.wav"; then
    echo 'Pipe selection did not change the model.' >&2
    exit 1
fi

# A rejected command must leave both the previous output and the source intact.
cp "$tone.mid" "$tmp/original.mid"
reject() {
    if "$renderer" "$@" >"$tmp/stdout" 2>"$tmp/stderr"; then
        echo "Unexpected success for $*" >&2
        exit 1
    fi
    test -s "$tmp/stderr"
    cmp "$tone.mid" "$tmp/original.mid"
    cmp "$tone.wav" "$tmp/replay.wav"
}
reject "$tone.mid" "$tone.mid"
reject "$tone.mid" "$tmp/replay.wav" --param 0=1.75
reject "$tone.mid" "$tmp/replay.wav" --param 4=nan
reject "$tone.mid" "$tmp/replay.wav" --rate 8000
reject "$tone.mid" "$tmp/replay.wav" --stage unknown
reject "$tone.mid" "$tmp/replay.wav" --channel 17
reject "$tone.mid" "$tmp/replay.wav" --preset 13
reject "$tone.mid" "$tmp/replay.wav" --pipe B3
reject "$tone.mid" "$tmp/replay.wav" --pipe Db6
reject "$tone.mid" "$tmp/replay.wav" --param 18=4.5
reject "$tone.mid" "$tmp/replay.wav" --channel 16
reject "$tone.mid" "$tmp/replay.wav" --param
echo 'PASS  CLI tone replay, room rendering, validation and file preservation'

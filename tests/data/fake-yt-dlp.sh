#!/bin/sh
# A stand-in for yt-dlp in tests: records every call and prints search results. FAKE_YTDLP_MODE: empty, fail.
[ -n "$FAKE_YTDLP_LOG" ] && printf '%s\n' "$*" >> "$FAKE_YTDLP_LOG"
[ "$FAKE_YTDLP_MODE" = fail ] && { echo "ERROR: fake failure" >&2; exit 1; }
# playing one video: print its description, whose stream is the local file in FAKE_YTDLP_MEDIA
case "$*" in
*"-- https://www.youtube.com/watch?v="*)
  cat <<JSON
{"id":"dQw4w9WgXcQ","title":"Test video","extractor":"youtube","extractor_key":"Youtube","webpage_url":"https://www.youtube.com/watch?v=dQw4w9WgXcQ","url":"$FAKE_YTDLP_MEDIA","duration":2}
JSON
  exit 0 ;;
esac
if [ "$FAKE_YTDLP_MODE" = empty ]; then
  echo '{"_type":"playlist","id":"q","title":"q","entries":[]}'
  exit 0
fi
cat <<'JSON'
{"_type":"playlist","id":"q","title":"q","entries":[
{"_type":"url","ie_key":"Youtube","id":"dQw4w9WgXcQ","url":"https://www.youtube.com/watch?v=dQw4w9WgXcQ","title":"First result","duration":212.0},
{"_type":"url","ie_key":"Youtube","id":"aaaaaaaaaaa","url":"https://www.youtube.com/watch?v=aaaaaaaaaaa","title":"Second é result 😀"},
{"_type":"url","ie_key":"Youtube","id":"bbbbbbbbbbb","url":"https://evil.example/x","title":"Not a YouTube link"}]}
JSON

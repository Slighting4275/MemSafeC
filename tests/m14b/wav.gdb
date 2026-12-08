echo M14B parser\n
bt
printf "parser channels=%u rate=%u frame_bytes=%u\n", channels, rate, frame_bytes
continue
echo M14B decode\n
bt
up
print bytes
printf "decode ptr=%p len=%lu frame_bytes=%lu first=%u,%u\n", bytes.ptr, bytes.len, frame_bytes, bytes.ptr[0], bytes.ptr[1]
continue
echo M14B finish\n
bt
print channel->scaled
printf "finish gain=%d ptr=%p len=%lu first=%.0f\n", gain, channel->scaled.ptr, channel->scaled.len, channel->scaled.ptr[0]

#!/bin/sh
set -eu
test -d state
# Publish activation only after apply has copied the validated settings.
touch state/requested

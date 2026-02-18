#!/usr/bin/env bash
# Example DeepStack face recognition container for Double-Take
# Run this on your Docker host. Replace port 80 if it conflicts with another service.

docker run -d \
  --name deepstack-face \
  -e VISION-FACE=True \
  -e VISION-RECOGNITION=True \
  -v deepstack-localstorage:/datastore \
  -p 80:5000 \
  deepquestai/deepstack:latest

# DeepStack will be available at http://YOUR_HOST_IP:80
# Point Double-Take's detectors.deepstack.url to this address.
# Make sure your firewall/network allows access from the Double-Take host.

# boards/raspberry-pi/https: The Pi's DNS and TLS for the admin's HTTPS client, with mbed TLS and Mozilla's root certificates.

MODULES += boards/raspberry-pi/https
boards/raspberry-pi/https.interface := boards/raspberry-pi/https/ca_bundle.hpp boards/raspberry-pi/https/log_source.hpp boards/raspberry-pi/https/pi_transport.hpp
boards/raspberry-pi/https.sources := boards/raspberry-pi/https/pi_transport.cpp
boards/raspberry-pi/https.depends := boards/raspberry-pi/circle boards/raspberry-pi/log boards/raspberry-pi/network interface/admin-fetch
boards/raspberry-pi/https.tests :=

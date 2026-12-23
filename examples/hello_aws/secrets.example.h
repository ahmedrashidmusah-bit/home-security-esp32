#pragma once
#define WIFI_NAME ""
#define WIFI_PASSWORD ""
#define AWS_ENDPOINT ""      // ends in -ats.iot.REGION.amazonaws.com
#define AWS_ROOT_CA R"PEM(
paste AmazonRootCA1.pem here
)PEM"
#define AWS_CERTIFICATE R"PEM(
paste the file ending in certificate.pem.crt here
)PEM"
#define AWS_PRIVATE_KEY R"PEM(
paste the file ending in private.pem.key here
)PEM"

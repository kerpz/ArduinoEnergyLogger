// wifi
#include <ESP8266WiFi.h>
// post
#include <ESP8266HTTPClient.h>
#include <WiFiClientSecureBearSSL.h>

#include "post.h"
uint16_t post_error = 0;
uint16_t wifi_error = 0;

static void recordPostError()
{
    if (post_error < UINT16_MAX) ++post_error;
}

static String formEncode(const char *input)
{
    const char hex[] = "0123456789ABCDEF";
    String encoded;
    for (const unsigned char *p = reinterpret_cast<const unsigned char *>(input); *p; ++p)
    {
        if ((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
            (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '~')
            encoded += static_cast<char>(*p);
        else
        {
            encoded += '%';
            encoded += hex[*p >> 4];
            encoded += hex[*p & 15];
        }
    }
    return encoded;
}

void postData(const String &data)
{
    if (WiFi.status() != WL_CONNECTED)
    {
        if (wifi_error < UINT16_MAX) ++wifi_error;
        return;
    }

    WiFiClientSecure secureClient;
    WiFiClient plainClient;
    WiFiClient *client = &plainClient;
    const String url(api_url);
    if (url.startsWith("https://"))
    {
        secureClient.setInsecure();
        secureClient.setTimeout(http_timeout > 0 ? http_timeout : 5000);
        client = &secureClient;
    }
    else if (!url.startsWith("http://"))
    {
        recordPostError();
        return;
    }

    HTTPClient http;
    http.setTimeout(http_timeout > 0 ? http_timeout : 5000);
    if (!http.begin(*client, url))
    {
        recordPostError();
        return;
    }
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    const int code = http.POST("api_key=" + formEncode(api_key) + data);
    if (code != HTTP_CODE_OK || http.getString() != "1")
        recordPostError();
    http.end();
}

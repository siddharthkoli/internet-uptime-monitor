// Setup type definitions for built-in Supabase Runtime APIs
import "jsr:@supabase/functions-js/edge-runtime.d.ts";
import { createClient } from 'jsr:@supabase/supabase-js@2';

Deno.serve(async (req) => {
  if (req.method !== "GET") {
    return new Response("Method Not Allowed", {
      status: 405
    });
  }

  const deviceId = new URL(req.url).searchParams.get("deviceId");
  if (!deviceId) {
    return new Response("Bad Request: Missing deviceId parameter", {
      status: 400
    });
  }

  const supabase = createClient(Deno.env.get("SUPABASE_URL"), Deno.env.get("SUPABASE_SERVICE_ROLE_KEY"));
  const { data, error } = await supabase.from("device_config").select("*").eq("device_id", deviceId);

  if (error) {
    console.error(`Error while getting data from DB: ${error.message}`);
    return new Response(JSON.stringify(error), {
      status: 400
    });
  }

  let responseData: Record<string, any> = {};
  if (data && data.length > 0) {
    data.forEach((item: any) => {
      responseData[item.config_name] = {
        config_value: item.config_value,
        config_type: item.config_type
      }
    });
  } else {
    return new Response("Not Found: No configuration found for the given deviceId", {
      status: 404
    });
  }
  return new Response(JSON.stringify(responseData));
});
